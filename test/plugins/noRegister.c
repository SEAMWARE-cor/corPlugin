//
// FILE            noRegister.c
//
// AUTHOR          Ken Zangelin
//
// Copyright 2026 Seamware
// SPDX-License-Identifier: Apache-2.0
//
// A plugin without the function that the loader looks for
//
#include "corTree/CorNode.h"            // corNodeLayout

extern int otherFunction(void);

int otherFunction(void)
{
  return 1;
}
