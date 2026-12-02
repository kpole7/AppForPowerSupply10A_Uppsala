/// @file compilation_time.cpp
/// This file should be compiled every time the “make” command is invoked

#include "compilation_time.h"

/// This text contains compilation date and time
std::string CompilationTime = std::string(__DATE__) + ", " + __TIME__;
