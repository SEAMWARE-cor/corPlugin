//
// FILE            noLayout.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// A plugin that says nothing about its node layout, linked with good.so, which does
//
extern int pluginRegister(int value);

int pluginRegister(int value)
{
  return value + 1;
}
