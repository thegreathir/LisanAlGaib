// -*-c++-*-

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

#ifndef BHV_SET_PLAY_H
#define BHV_SET_PLAY_H

#include <rcsc/geom/vector_2d.h>
#include "soccer_action.hpp"

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {


class WorldModel;


class Bhv_SetPlay
    : public SoccerBehavior {
public:
    Bhv_SetPlay()
      { }

    bool execute( PlayerAgent * agent );

    static
    Vector2D get_avoid_circle_point( const WorldModel & world,
                                           const Vector2D & target_point );

    static
    double get_set_play_dash_power( const PlayerAgent * agent );

    static
    bool is_kicker( const PlayerAgent * agent );

    static
    bool is_delaying_tactics_situation( const PlayerAgent * agent );

private:
    void doBasicTheirSetPlayMove( PlayerAgent * agent );

};

} // namespace lisan_al_gaib::agent::iso
#endif
