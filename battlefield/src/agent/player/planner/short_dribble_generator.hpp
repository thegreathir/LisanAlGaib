// -*-c++-*-

/*!
  \file short_dribble_generator.h
  \brief short step dribble course generator Header File
*/

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 3 of the License, or (at your option) any later version.

 This library is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 Lesser General Public License for more details.

 You should have received a copy of the GNU Lesser General Public
 License along with this library; if not, write to the Free Software
 Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

 *EndCopyright:
 */

/////////////////////////////////////////////////////////////////////

#ifndef SHORT_DRIBBLE_GENERATOR_H
#define SHORT_DRIBBLE_GENERATOR_H

#include "cooperative_action.hpp"

#include "abstract_player_object.hpp"
#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>

#include <vector>

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {


class PlayerObject;
class WorldModel;


class ShortDribbleGenerator {
private:

    GameTime M_update_time;
    int M_total_count;

    Vector2D M_first_ball_pos;
    Vector2D M_first_ball_vel;

    GameTime M_queued_action_time;
    CooperativeAction::Ptr M_queued_action;

    std::vector< CooperativeAction::Ptr > M_courses;

    // private for singleton
    ShortDribbleGenerator( const ShortDribbleGenerator & ) = delete;
    ShortDribbleGenerator & operator=( const ShortDribbleGenerator & ) = delete;
public:
    ShortDribbleGenerator();
    void reset() {
        clear();
        M_update_time.assign( -1, 0 );
        M_queued_action_time.assign( 0, 0 );
        M_queued_action.reset();
    }

    void generate( const WorldModel & wm );

    void setQueuedAction( const WorldModel & wm,
                          CooperativeAction::Ptr action );

    const std::vector< CooperativeAction::Ptr > & courses( const WorldModel & wm )
      {
          generate( wm );
          return M_courses;
      }

private:

    void clear();

    void createCourses( const WorldModel & wm );

    void simulateDashes( const WorldModel & wm );

    void simulateKickTurnsDashes( const WorldModel & wm,
                                  const AngleDeg & dash_angle,
                                  const int n_turn );

    void createSelfCache( const WorldModel & wm,
                          const AngleDeg & dash_angle,
                          const int n_turn,
                          const int n_dash,
                          std::vector< Vector2D > & self_cache );

    bool checkOpponent( const WorldModel & wm,
                        const Vector2D & ball_trap_pos,
                        const int dribble_step );
};

} // namespace lisan_al_gaib::agent::iso
#endif
