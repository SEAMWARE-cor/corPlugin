//
// FILE            corPluginTest.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
#define _GNU_SOURCE                     // mkdtemp, setenv, RTLD_NOLOAD

#include <dlfcn.h>                      // dlopen, dlclose
#include <errno.h>                      // errno
#include <stdio.h>                      // snprintf, fopen, fputs, fclose
#include <stdlib.h>                     // malloc, free, mkdtemp, setenv, unsetenv
#include <string.h>                     // memset, strcmp, strlen, strrchr, strstr
#include <sys/stat.h>                   // mkdir
#include <unistd.h>                     // rmdir, unlink

#include "corArgs/CorArgInfo.h"         // CorArgInfo
#include "corArgs/corArgsInit.h"        // corArgInfoV
#include "corBase/corExePath.h"         // corExePath
#include "corBase/corUnitTest.h"        // COR_TEST, COR_CHECK*
#include "corPlugin/corPlugin.h"
#include "corPlugin/version.h"          // CORPLUGIN_VERSION

#include "mocks.h"                      // reallocMock

typedef int (*RegisterFunc)(int value);


//
// pluginPath - a plugin of test/plugins: its .so is beside the test program, in test/plugins
//
static const char* pluginPath(const char* name)
{
  static char path[1024];
  char        exe[512] = "";

  COR_CHECK(corExePath(exe, sizeof(exe)));
  char* slashP = strrchr(exe, '/');
  if (slashP != NULL)
    *slashP = 0;
  snprintf(path, sizeof(path), "%s/test/plugins/%s.so", exe, name);

  return path;
}


//
// A directory of its own for a test, with empty files in it
//
static char dir[] = "/tmp/corPluginTest.XXXXXX";

static void dirCreate(void)
{
  COR_CHECK(mkdtemp(dir) != NULL);
}

static const char* dirFile(const char* name)
{
  static char path[512];

  snprintf(path, sizeof(path), "%s/%s", dir, name);
  return path;
}

static void fileCreate(const char* name, const char* content)
{
  FILE* fP = fopen(dirFile(name), "w");

  COR_CHECK(fP != NULL);
  if (fP != NULL)
  {
    fputs(content, fP);
    fclose(fP);
  }
}


COR_TEST(version)
{
  COR_CHECK_STR(corPluginVersion(), CORPLUGIN_VERSION);
}


COR_TEST(baseDir)
{
  COR_CHECK_STR(corPluginBaseDir(), NULL);

  COR_CHECK_STR(corPluginSetBaseDir("/opt/plugins", NULL), "/opt/plugins");
  COR_CHECK_STR(corPluginBaseDir(), "/opt/plugins");

  unsetenv("COR_PLUGIN_TEST_DIR");
  COR_CHECK_STR(corPluginSetBaseDir("/opt/other", "COR_PLUGIN_TEST_DIR"), "/opt/other");
  COR_CHECK_STR(corPluginBaseDir(), "/opt/other");

  setenv("COR_PLUGIN_TEST_DIR", "/from/env", 1);
  COR_CHECK_STR(corPluginSetBaseDir("/opt/plugins", "COR_PLUGIN_TEST_DIR"), "/from/env");
  COR_CHECK_STR(corPluginBaseDir(), "/from/env");
}


COR_TEST(resolve)
{
  char path[64];

  corPluginResolve("/base", "db", "currentState", "mongoc", path, sizeof(path));
  COR_CHECK_STR(path, "/base/db/currentState/mongoc.so");
  corPluginResolve("/base", "bridge", NULL, "dds", path, sizeof(path));
  COR_CHECK_STR(path, "/base/bridge/dds.so");
  corPluginResolve("/base", "bridge", NULL, "./my.so", path, sizeof(path));
  COR_CHECK_STR(path, "./my.so");
  corPluginResolve("/base", "db", "currentState", "/abs/my.so", path, sizeof(path));
  COR_CHECK_STR(path, "/abs/my.so");
}


COR_TEST(resolveEveryBufferSize)
{
  const char* nameV[]     = { "dds", "/a/path/to/dds.so" };
  const char* expectedV[] = { "/base/bridge/dds.so", "/a/path/to/dds.so" };

  for (int ix = 0; ix < 2; ix++)
  {
    for (int size = 1; size <= 24; size++)
    {
      char* path = (char*) malloc(size);
      int   len  = strlen(expectedV[ix]);

      memset(path, 'x', size);
      corPluginResolve("/base", "bridge", NULL, nameV[ix], path, size);
      COR_CHECK_INT(strlen(path), (size > len) ? len : size - 1);
      COR_CHECK(strncmp(path, expectedV[ix], strlen(path)) == 0);
      free(path);
    }

    char guard[16] = "untouched";
    corPluginResolve("/base", "bridge", NULL, nameV[ix], &guard[1], 0);
    corPluginResolve("/base", "bridge", NULL, nameV[ix], &guard[1], -1);
    COR_CHECK_STR(guard, "untouched");
  }
}


COR_TEST(openAndClose)
{
  char         error[256] = "before";
  const char*  path       = pluginPath("good");
  RegisterFunc func       = (RegisterFunc) corPluginOpen(path, "pluginRegister", error, sizeof(error));

  COR_CHECK_STR(error, "");
  COR_CHECK(func != NULL);
  if (func != NULL)
    COR_CHECK_INT(func(41), 42);
  COR_CHECK(corPluginRefused() == false);

  void* handle = dlopen(path, RTLD_NOW | RTLD_NOLOAD);
  COR_CHECK(handle != NULL);
  dlclose(handle);

  corPluginCloseAll();
  COR_CHECK(dlopen(path, RTLD_NOW | RTLD_NOLOAD) == NULL);
  corPluginCloseAll();                                                 // nothing left to close
  COR_CHECK(corPluginOpen(path, "pluginRegister", NULL, 0) != NULL);   // and it can be opened again
  corPluginCloseAll();
  COR_CHECK(dlopen(path, RTLD_NOW | RTLD_NOLOAD) == NULL);
}


COR_TEST(openMany)
{
  const char* path = pluginPath("good");

  for (int ix = 0; ix < 100; ix++)
    COR_CHECK(corPluginOpen(path, "pluginRegister", NULL, 0) != NULL);

  corPluginCloseAll();                                                 // the .so is out when each of the 100 is closed
  COR_CHECK(dlopen(path, RTLD_NOW | RTLD_NOLOAD) == NULL);
}


//
// failure - a plugin that is not opened: NULL, the reason, and the .so not left open; without an error buffer too
//
static void failure(const char* path, const char* reason, const char* reason2, bool refused)
{
  char error[1024];

  COR_CHECK(corPluginOpen(path, "pluginRegister", error, sizeof(error)) == NULL);
  if (COR_CHECK(strstr(error, reason) != NULL) == false || COR_CHECK(strstr(error, reason2) != NULL) == false)
    COR_CHECK_STR(error, reason);
  COR_CHECK(corPluginRefused() == refused);
  COR_CHECK(dlopen(path, RTLD_NOW | RTLD_NOLOAD) == NULL);

  COR_CHECK(corPluginOpen(path, "pluginRegister", NULL, 0) == NULL);

  for (int size = 1; size <= (int) sizeof(error); size += 13)
  {
    char* buf = (char*) malloc(size);

    COR_CHECK(corPluginOpen(path, "pluginRegister", buf, size) == NULL);
    COR_CHECK_INT(strlen(buf), ((int) strlen(error) < size) ? (int) strlen(error) : size - 1);
    free(buf);
  }

  char guard[16] = "untouched";
  COR_CHECK(corPluginOpen(path, "pluginRegister", &guard[1], 0) == NULL);
  COR_CHECK(corPluginOpen(path, "pluginRegister", &guard[1], -1) == NULL);
  COR_CHECK_STR(guard, "untouched");
}


COR_TEST(openNotFound)
{
  failure("/nowhere/plugin.so", "not found", "", false);
}


COR_TEST(openNotAPlugin)
{
  dirCreate();
  fileCreate("text.so", "this is no shared library\n");
  failure(dirFile("text.so"), "dlopen(", "text.so", false);
  unlink(dirFile("text.so"));
  rmdir(dir);
}


COR_TEST(openWithoutTheFunction)
{
  failure(pluginPath("noRegister"), "dlsym(", "pluginRegister", false);
}


COR_TEST(openWithAnUnresolvedSymbol)
{
  failure(pluginPath("unresolved"), "dlopen(", "functionOfNobody", false);
}


COR_TEST(refusedOtherLayout)
{
  failure(pluginPath("otherLayout"), "refused - ", "plugin: CorNode layout 3; broker: CorNode layout 2", true);
}


COR_TEST(refusedNoLayout)
{
  failure(pluginPath("noLayoutAlone"), "refused - ", "plugin: CorNode layout 1, or older", true);
}


COR_TEST(refusedLayoutOfADependency)
{
  void* handle = dlopen(pluginPath("noLayout"), RTLD_NOW);

  COR_CHECK((handle != NULL) && (dlsym(handle, "corNodeLayout") != NULL));      // good.so's
  if (handle != NULL)
    dlclose(handle);
  failure(pluginPath("noLayout"), "refused - ", "plugin: CorNode layout 1, or older", true);
}


COR_TEST(refusedStays)
{
  corPluginOpen(pluginPath("otherLayout"), "pluginRegister", NULL, 0);
  COR_CHECK(corPluginOpen(pluginPath("good"), "pluginRegister", NULL, 0) != NULL);
  COR_CHECK(corPluginRefused());
  corPluginCloseAll();
}


#if defined(__linux__)    // mocks
static void* noMemory(void* p, size_t size)
{
  (void) p;
  (void) size;
  return NULL;
}

COR_TEST(openOutOfMemory)
{
  char        error[256];
  const char* path = pluginPath("good");

  reallocMock = noMemory;
  COR_CHECK(corPluginOpen(path, "pluginRegister", error, sizeof(error)) == NULL);
  COR_CHECK(strncmp(error, "out of memory", 13) == 0);
  COR_CHECK(corPluginOpen(path, "pluginRegister", NULL, 0) == NULL);
  COR_CHECK(corPluginRefused() == false);
  reallocMock = NULL;

  COR_CHECK(dlopen(path, RTLD_NOW | RTLD_NOLOAD) == NULL);
  COR_CHECK(corPluginOpen(path, "pluginRegister", error, sizeof(error)) != NULL);
  corPluginCloseAll();
}
#endif  // mocks


COR_TEST(scanNames)
{
  char        buf[64];
  const char* fileV[] = { "mongoc.so", "a.so", "corDB.so", ".so", "readme.txt", "so", "x.so.1", "none" };

  dirCreate();
  COR_CHECK_STR(corPluginScanNames(dirFile("none"), '|', buf, sizeof(buf)), NULL);            // no such directory
  COR_CHECK_STR(corPluginScanNames(dir, '|', buf, sizeof(buf)), NULL);                        // nothing in it

  for (int ix = 4; ix < 8; ix++)
    fileCreate(fileV[ix], "");
  COR_CHECK_STR(corPluginScanNames(dir, '|', buf, sizeof(buf)), NULL);                        // no plugin

  for (int ix = 0; ix < 4; ix++)
    fileCreate(fileV[ix], "");
  COR_CHECK_STR(corPluginScanNames(dir, '|', buf, sizeof(buf)), "a|corDB|mongoc");
  COR_CHECK_STR(corPluginScanNames(dir, ',', buf, sizeof(buf)), "a,corDB,mongoc");

  for (int ix = 0; ix < 8; ix++)
    unlink(dirFile(fileV[ix]));
  rmdir(dir);
}


//
// What does not fit is left out: whole names, one separator between two of them, no byte outside
//
COR_TEST(scanNamesEveryBufferSize)
{
  const char* fileV[] = { "aaaa.so", "bbbbbbbb.so", "cc.so" };

  dirCreate();
  for (int ix = 0; ix < 3; ix++)
    fileCreate(fileV[ix], "");

  for (int size = 1; size <= 20; size++)
  {
    char*       buf      = (char*) malloc(size);
    const char* expected = (size > 16) ? "aaaa|bbbbbbbb|cc" : (size > 13) ? "aaaa|bbbbbbbb" : (size > 7) ? "aaaa|cc" : (size > 4) ? "aaaa" : (size > 2) ? "cc" : "";

    COR_CHECK_STR(corPluginScanNames(dir, '|', buf, size), expected);
    free(buf);
  }

  char guard[16] = "untouched";
  COR_CHECK_STR(corPluginScanNames(dir, '|', &guard[1], 0), NULL);
  COR_CHECK_STR(corPluginScanNames(dir, '|', &guard[1], -1), NULL);
  COR_CHECK_STR(guard, "untouched");

  for (int ix = 0; ix < 3; ix++)
    unlink(dirFile(fileV[ix]));
  rmdir(dir);
}


COR_TEST(scanNamesLimits)
{
  char buf[4096];
  char name[80];
  int  names = 1;

  dirCreate();
  snprintf(name, sizeof(name), "%063d.so", 0);
  fileCreate(name, "");
  COR_CHECK_INT(strlen(corPluginScanNames(dir, '|', buf, sizeof(buf))), 63);
  unlink(dirFile(name));

  snprintf(name, sizeof(name), "%064d.so", 0);                         // too long for a name
  fileCreate(name, "");
  COR_CHECK_STR(corPluginScanNames(dir, '|', buf, sizeof(buf)), NULL);
  unlink(dirFile(name));

  for (int ix = 0; ix < 40; ix++)
  {
    snprintf(name, sizeof(name), "p%02d.so", ix);
    fileCreate(name, "");
  }
  corPluginScanNames(dir, '|', buf, sizeof(buf));
  for (char* cP = buf; *cP != 0; cP++)
    names += (*cP == '|');
  COR_CHECK_INT(names, 32);

  for (int ix = 0; ix < 40; ix++)
  {
    snprintf(name, sizeof(name), "p%02d.so", ix);
    unlink(dirFile(name));
  }
  rmdir(dir);
}


COR_TEST(argUpdate)
{
  CorArgInfo infoV[] =
  {
    { .type = CorArgSeparator, .description = "separator" },
    { .longName = "--port",   .shortName = "-p", .type = CorArgInt,    .description = "port" },
    { .longName = "--api",    .shortName = "-a", .type = CorArgString, .description = "API" },
    { .longName = "--bridge", .shortName = "-b", .type = CorArgString, .description = "bridge" },
    { .longName = "",         .shortName = "",   .type = CorArgEnd }
  };

  dirCreate();
  mkdir(dirFile("api"), 0755);
  mkdir(dirFile("bridge"), 0755);
  mkdir(dirFile("empty"), 0755);
  fileCreate("api/two.so", "");
  fileCreate("api/one.so", "");
  fileCreate("bridge/three.so", "");

  corPluginArgUpdate("--api", "api");                                  // no options yet, and no base directory
  corPluginSetBaseDir(dir, NULL);
  corPluginArgUpdate("--api", "api");                                  // no options yet
  corArgInfoV = infoV;
  corPluginSetBaseDir(NULL, NULL);
  corPluginArgUpdate("--api", "api");                                  // no base directory
  COR_CHECK_STR(infoV[2].description, "API");

  corPluginSetBaseDir(dir, NULL);
  for (int ix = 0; ix < 20; ix++)
    corPluginArgUpdate("--unknown", "api");
  corPluginArgUpdate("--api", "empty");
  corPluginArgUpdate("--api", "none");
  COR_CHECK_STR(infoV[2].description, "API");

  corPluginArgUpdate("--api", "api");
  corPluginArgUpdate("--bridge", "bridge");
  COR_CHECK_STR(infoV[0].description, "separator");
  COR_CHECK_STR(infoV[1].description, "port");
  COR_CHECK_STR(infoV[2].description, "one|two");
  COR_CHECK_STR(infoV[3].description, "three");

  for (int ix = 2; ix < 8; ix++)                                       // eight options at most
    corPluginArgUpdate("--port", "api");
  COR_CHECK_STR(infoV[1].description, "one|two");
  corPluginArgUpdate("--port", "bridge");
  COR_CHECK_STR(infoV[1].description, "one|two");
  COR_CHECK_STR(infoV[2].description, "one|two");

  unlink(dirFile("api/two.so"));
  unlink(dirFile("api/one.so"));
  unlink(dirFile("bridge/three.so"));
  rmdir(dirFile("api"));
  rmdir(dirFile("bridge"));
  rmdir(dirFile("empty"));
  rmdir(dir);
}
