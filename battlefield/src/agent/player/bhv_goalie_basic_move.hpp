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

#ifndef AGENT2D_BHV_GOALIE_BASIC_MOVE_H
#define AGENT2D_BHV_GOALIE_BASIC_MOVE_H

#include <rcsc/geom/vector_2d.h>
#include "soccer_action.hpp"

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {


class Formation;


class Bhv_GoalieBasicMove
    : public SoccerBehavior {
public:

    Bhv_GoalieBasicMove()
      { }

    bool execute( PlayerAgent * agent );

private:

    Vector2D getTargetPoint( PlayerAgent * agent );
    double getBasicDashPower( PlayerAgent * agent,
                              const Vector2D & move_point );

    bool doPrepareDeepCross( PlayerAgent * agent,
                             const Vector2D & move_point );
    bool doStopAtMovePoint( PlayerAgent * agent,
                            const Vector2D & move_point );
    bool doMoveForDangerousState( PlayerAgent * agent,
                                  const Vector2D & move_point );
    bool doCorrectX( PlayerAgent * agent,
                     const Vector2D & move_point );
    bool doCorrectBodyDir( PlayerAgent * agent,
                           const Vector2D & move_point,
                           const bool consider_opp );
    bool doGoToMovePoint( PlayerAgent * agent,
                          const Vector2D & move_point );


    void doGoToPointLookBall( PlayerAgent * agent,
                              const Vector2D & target_point,
                              const AngleDeg & body_angle,
                              const double & dist_thr,
                              const double & dash_power,
                              const double & back_power_rate = 0.7 );

};

} // namespace lisan_al_gaib::agent::iso
#endif
