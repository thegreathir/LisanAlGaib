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

#include "soccer_role.hpp"

#include "role_center_back.hpp"
#include "role_center_forward.hpp"
#include "role_defensive_half.hpp"
#include "role_goalie.hpp"
#include "role_offensive_half.hpp"
#include "role_side_back.hpp"
#include "role_side_forward.hpp"
#include "role_side_half.hpp"

#include "world_model.hpp"
#include <rcsc/game_mode.h>

#include "iso_context.hpp"

namespace lisan_al_gaib::agent::iso {

/*-------------------------------------------------------------------*/
/*!

*/
SoccerRole::Ptr
SoccerRole::create( const std::string & name )
{
    if ( RoleGoalie::name() == name ) return RoleGoalie::create();
    if ( RoleCenterBack::name() == name ) return RoleCenterBack::create();
    if ( RoleSideBack::name() == name ) return RoleSideBack::create();
    if ( RoleDefensiveHalf::name() == name ) return RoleDefensiveHalf::create();
    if ( RoleOffensiveHalf::name() == name ) return RoleOffensiveHalf::create();
    if ( RoleSideHalf::name() == name ) return RoleSideHalf::create();
    if ( RoleSideForward::name() == name ) return RoleSideForward::create();
    if ( RoleCenterForward::name() == name ) return RoleCenterForward::create();
    return nullptr;
}


/*-------------------------------------------------------------------*/
/*!

*/
bool
SoccerRole::acceptExecution( const WorldModel & wm )
{
    if ( wm.gameMode().type() == GameMode::PlayOn )
    {
        return true;
    }

    return false;
}

} // namespace lisan_al_gaib::agent::iso
