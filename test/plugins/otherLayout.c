//
// FILE            otherLayout.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// A plugin built with a CorNode.h of another node layout than the loader's
//
extern const int corNodeLayout;
extern int       pluginRegister(int value);

const int corNodeLayout = 3;

int pluginRegister(int value)
{
  return value + 1;
}
