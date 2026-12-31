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

#ifndef AGENT2D_BHV_GOALIE_CHASE_BALL_H
#define AGENT2D_BHV_GOALIE_CHASE_BALL_H

#include "soccer_action.hpp"
#include <rcsc/geom/vector_2d.h>

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {

class Bhv_GoalieChaseBall
    : public SoccerBehavior {
private:


public:

    bool execute( PlayerAgent * agent );

    static
    bool is_ball_chase_situation( const PlayerAgent * agent );
    static
    bool is_ball_shoot_moving( const PlayerAgent * agent );

private:
    void doGoToCatchPoint( PlayerAgent * agent,
                           const Vector2D & target_point );

};

} // namespace lisan_al_gaib::agent::iso
#endif
