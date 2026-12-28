//
// FILE            unresolved.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// A plugin that needs a function that nobody has
//
#include "corTree/CorNode.h"            // corNodeLayout

extern int functionOfNobody(int value);
extern int pluginRegister(int value);

int pluginRegister(int value)
{
  return functionOfNobody(value);
}
