// -*-c++-*-

/*!
  \file strict_check_pass_generator.h
  \brief strict checked pass course generator Header File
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

#ifndef STRICT_CHECK_PASS_GENERATOR_H
#define STRICT_CHECK_PASS_GENERATOR_H

#include "cooperative_action.hpp"

#include "abstract_player_object.hpp"
#include <rcsc/geom/vector_2d.h>
#include <rcsc/game_time.h>

#include <vector>

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {


class PlayerObject;
class WorldModel;


/*!
  \class StrictCheckPassGenerator
 */
class StrictCheckPassGenerator {
public:

    struct Receiver {
        const AbstractPlayerObject * player_;
        Vector2D pos_;
        Vector2D vel_;
        Vector2D inertia_pos_;
        double speed_;
        double penalty_distance_;
        int penalty_step_;
        AngleDeg angle_from_ball_;
    private:
        Receiver();
    public:
        Receiver( const AbstractPlayerObject * p,
                  const Vector2D & first_ball_pos );
    };

    typedef std::vector< Receiver > ReceiverCont;

    struct Opponent {
        const AbstractPlayerObject * player_;
        Vector2D pos_;
        Vector2D vel_;
        double speed_;
        double bonus_distance_;
    private:
        Opponent();
    public:
        explicit
        Opponent( const AbstractPlayerObject * p );
    };

    typedef std::vector< Opponent > OpponentCont;

private:

    GameTime M_update_time;
    int M_total_count;
    char M_pass_type;

    const AbstractPlayerObject * M_passer; //!< estimated passer player
    GameTime M_start_time; //!< pass action start time
    Vector2D M_first_point; //!< first ball point

    ReceiverCont M_receiver_candidates;
    OpponentCont M_opponents;

    int M_direct_size;
    int M_leading_size;
    int M_through_size;
    std::vector< CooperativeAction::Ptr > M_courses;


    // private for singleton
    StrictCheckPassGenerator( const StrictCheckPassGenerator & ) = delete;
    StrictCheckPassGenerator & operator=( const StrictCheckPassGenerator & ) = delete;
public:
    StrictCheckPassGenerator();
    void reset() { clear(); M_update_time.assign( -1, 0 ); }

    void generate( const WorldModel & wm );

    const std::vector< CooperativeAction::Ptr > & courses( const WorldModel & wm )
      {
          generate( wm );
          return M_courses;
      }

private:

    void clear();

    /*!
      \brief estimate passer player and set it to M_passer.
      \param wm world model reference
     */
    void updatePasser( const WorldModel & wm );

    void updateReceivers( const WorldModel & wm );
    void updateOpponents( const WorldModel & wm );

    void createCourses( const WorldModel & wm );

    void createDirectPass( const WorldModel & wm ,
                           const Receiver & receiver );
    void createLeadingPass( const WorldModel & wm ,
                            const Receiver & receiver );

    void createThroughPass( const WorldModel & wm ,
                            const Receiver & receiver );

    void createPassCommon( const WorldModel & wm,
                           const Receiver & receiver,
                           const Vector2D & receive_point,
                           const int min_step,
                           const int max_step,
                           const double & min_first_ball_speed,
                           const double & max_first_ball_speed,
                           const double & min_receive_ball_speed,
                           const double & max_receive_ball_speed,
                           const double & ball_move_dist,
                           const AngleDeg & ball_move_angle,
                           const char * description );

    int getNearestReceiverUnum( const Vector2D & pos );

    int predictReceiverReachStep( const Receiver & receiver,
                                  const Vector2D & pos,
                                  const bool use_penalty );

    int predictOpponentsReachStep( const WorldModel & wm,
                                   const Vector2D & first_ball_pos,
                                   const double & first_ball_speed,
                                   const AngleDeg & ball_move_angle,
                                   const Vector2D & receive_point,
                                   const int max_cycle,
                                   const AbstractPlayerObject ** opponent );
    int predictOpponentReachStep( const WorldModel & wm,
                                  const Opponent & opponent,
                                  const Vector2D & first_ball_pos,
                                  const Vector2D & first_ball_vel,
                                  const AngleDeg & ball_move_angle,
                                  const Vector2D & receive_point,
                                  const int max_cycle );
};

} // namespace lisan_al_gaib::agent::iso
#endif
