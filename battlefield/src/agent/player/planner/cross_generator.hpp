// -*-c++-*-

/*!
  \file cross_generator.h
  \brief cross pass generator Header File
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

#ifndef CROSS_GENERATOR_H
#define CROSS_GENERATOR_H

#include "pass.hpp"

#include "abstract_player_object.hpp"
#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>

#include <vector>

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {


class PlayerObject;
class WorldModel;



class CrossGenerator {
private:
    GameTime M_update_time{ -1, 0 };
    int M_total_count;

    const AbstractPlayerObject * M_passer; //!< estimated passer
    Vector2D M_first_point;

    AbstractPlayerObject::Cont M_receiver_candidates;
    AbstractPlayerObject::Cont M_opponents;

    std::vector< CooperativeAction::Ptr > M_courses;


    // private for singleton
    CrossGenerator( const CrossGenerator & ) = delete;
    CrossGenerator & operator=( const CrossGenerator & ) = delete;
public:
    CrossGenerator();
    void reset() { clear(); M_update_time.assign( -1, 0 ); }

    void generate( const WorldModel & wm );

    const std::vector< CooperativeAction::Ptr > & courses( const WorldModel & wm )
      {
          generate( wm );
          return M_courses;
      }

private:

    void clear();

    void updatePasser( const WorldModel & wm );
    void updateReceivers( const WorldModel & wm );
    void updateOpponents( const WorldModel & wm );

    void createCourses( const WorldModel & wm );
    void createCross( const WorldModel & wm,
                      const AbstractPlayerObject * receiver );

    bool checkOpponent( const Vector2D & first_ball_pos,
                        const AbstractPlayerObject * receiver,
                        const Vector2D & receive_pos,
                        const double & first_ball_speed,
                        const AngleDeg & ball_move_angle,
                        const int max_cycle );

    double getMinimumAngleWidth( const double & target_dist,
                                 const AngleDeg & target_angle );

};

} // namespace lisan_al_gaib::agent::iso
#endif
