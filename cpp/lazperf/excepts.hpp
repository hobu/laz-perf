/*
===============================================================================

  FILE:  excepts.hpp
  
  CONTENTS:
    Exception types

  PROGRAMMERS:

    martin.isenburg@rapidlasso.com  -  http://rapidlasso.com
    uday.karan@gmail.com - Hobu, Inc.
  
  COPYRIGHT:
  
    (c) 2007-2014, martin isenburg, rapidlasso - tools to catch reality
    (c) 2014, Uday Verma, Hobu, Inc.

    This is free software; you can redistribute and/or modify it under the
    terms of the Apache Public License 2.0 published by the Apache Software
    Foundation. See the COPYING file for more information.

    This software is distributed WITHOUT ANY WARRANTY and without even the
    implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
  
  CHANGE HISTORY:
  
===============================================================================
*/

#ifndef __excepts_hpp__
#define __excepts_hpp__

#include <stdexcept>

// Some platforms, macOS among them, only match an exception thrown by a shared library with
// a handler outside it if the type is visible in both. This is set here rather than with
// LAZPERF_EXPORT, which is empty in the installed headers, so that it also works for code
// built with hidden visibility. Windows matches exceptions by name and needs no export.
#if defined(_WIN32) || defined(LAZPERF_VENDORED)
#define LAZPERF_EXCEPTION
#else
#define LAZPERF_EXCEPTION __attribute__((visibility ("default")))
#endif

namespace lazperf
{

struct LAZPERF_EXCEPTION error : public std::runtime_error
{
    error(const std::string& what) : std::runtime_error(what)
    {}
};

} // namespace lazperf

#endif // __excepts_hpp__
