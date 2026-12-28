//
// FILE            good.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// A plugin as they are: built with corTree's CorNode.h, whose corNodeLayout is in it
//
#include "corTree/CorNode.h"            // corNodeLayout

extern int pluginRegister(int value);

int pluginRegister(int value)
{
  return value + 1;
}
