// -*-c++-*-

/*!
  \file self_pass_generator.h
  \brief self pass generator Header File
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

#ifndef SELF_PASS_GENERATOR_H
#define SELF_PASS_GENERATOR_H

#include "cooperative_action.hpp"

#include "abstract_player_object.hpp"
#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>

#include <vector>

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {


class PlayerObject;
class WorldModel;


class SelfPassGenerator {
private:

    GameTime M_update_time;
    int M_total_count;

    std::vector< CooperativeAction::Ptr > M_courses;

    // private for singleton
    SelfPassGenerator( const SelfPassGenerator & ) = delete;
    SelfPassGenerator & operator=( const SelfPassGenerator & ) = delete;
public:
    SelfPassGenerator();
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

    void createSelfCache( const WorldModel & wm,
                          const AngleDeg & dash_angle,
                          const int n_turn,
                          const int n_dash,
                          std::vector< Vector2D > & self_cache );

    bool canKick( const WorldModel & wm,
                  const int n_turn,
                  const int n_dash,
                  const Vector2D & receive_pos );

    bool checkOpponent( const WorldModel & wm,
                        const int n_turn,
                        const int n_dash,
                        const Vector2D & ball_pos,
                        const Vector2D & receive_pos );

};

} // namespace lisan_al_gaib::agent::iso
#endif
