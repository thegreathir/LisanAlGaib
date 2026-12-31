// -*-c++-*-

/*!
  \file soccer_role.cpp
  \brief abstract player role class Header File
*/

/*
 *Copyright:

  Copyright (C) Hidehisa AKIYAMA

  This code is free software; you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation; either version 3, or (at your option)
  any later version.

  This code is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this code; see the file COPYING.  If not, write to
  the Free Software Foundation, 675 Mass Ave, Cambridge, MA 02139, USA.

 *EndCopyright:
 */

/////////////////////////////////////////////////////////////////////

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "intercept_evaluator.hpp"
#include "intercept_evaluator_sample.hpp"

#include "iso_context.hpp"

namespace lisan_al_gaib::agent::iso {

/*-------------------------------------------------------------------*/
InterceptEvaluator::Ptr
InterceptEvaluator::create( const std::string & /*name*/ )
{
    // Phase 1 D parity: in the frozen vcpkg build of helios-base (0001-expose-libraries-and-install.patch),
    // sample_player links statically against libhelios_base_player.a without --whole-archive, so
    // intercept_evaluator_sample.cpp.o (which only registers via rcss::RegHolder static init) is not
    // linked into sample_player, and InterceptEvaluator::create("Default") returns nullptr.
    return nullptr;
}

} // namespace lisan_al_gaib::agent::iso
