// -*-c++-*-

/*!
  \file clear_generator.h
  \brief clear kick generator Header File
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

#ifndef CLEAR_GENERATOR_H
#define CLEAR_GENERATOR_H

#include "cooperative_action.hpp"

#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>

#include <vector>

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {


class AbstractPlayerObject;
class PlayerObject;
class WorldModel;



class ClearGenerator {
private:

    GameTime M_update_time;
    int M_total_count;

    std::vector< CooperativeAction::Ptr > M_courses;


    // private for singleton
    ClearGenerator( const ClearGenerator & ) = delete;
    ClearGenerator & operator=( const ClearGenerator & ) = delete;
public:
    ClearGenerator();
    void reset() { clear(); M_update_time.assign( -1, 0 ); }

    void generate( const WorldModel & wm );

    const std::vector< CooperativeAction::Ptr > & courses( const WorldModel & wm )
      {
          generate( wm );
          return M_courses;
      }

private:

    void clear();

    void createCourses( const WorldModel & wm );

    int predictOpponentsReachStep( const WorldModel & wm,
                                   const Vector2D & first_ball_pos,
                                   const double & first_ball_speed,
                                   const AngleDeg & ball_move_angle );
    int predictOpponentReachStep( const AbstractPlayerObject * opponent,
                                  const Vector2D & first_ball_pos,
                                  const Vector2D & first_ball_vel,
                                  const AngleDeg & ball_move_angle,
                                  const int max_cycle );
};

} // namespace lisan_al_gaib::agent::iso
#endif
