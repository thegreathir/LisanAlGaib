// -*-c++-*-

/*!
  \file field_analyzer.h
  \brief miscellaneous field analysis class Header File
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

#ifndef FIELD_ANALYZER_H
#define FIELD_ANALYZER_H

#include "predict_state.hpp"
#include "abstract_player_object.hpp"
#include "iso_common.hpp"
#include "iso_params.hpp"

#include <rcsc/geom/voronoi_diagram.h>
#include <rcsc/geom/vector_2d.h>
#include "player_object.hpp"
#include <cmath>

namespace lisan_al_gaib::agent::iso {

class AbstractPlayerObject;
class PlayerType;
class ServerParam;
class StaminaModel;
class WorldModel;


class PassChecker;

class FieldAnalyzer {
private:

    GameTime M_update_time{ 0, 0 };
    // Mirrors upstream helios-base `FieldAnalyzer::can_shoot_from` function-local
    // `static const double SHOOT_ANGLE_THRESHOLD = ( is_self ? 20.0 : 15.0 );`
    // as an instance-owned field so each player matches its own upstream process
    // while keeping zero mutable statics across agents/runs.
    mutable double M_can_shoot_angle_thr{ -1.0 };
    VoronoiDiagram M_all_players_voronoi_diagram;
    VoronoiDiagram M_teammates_voronoi_diagram;
    VoronoiDiagram M_pass_voronoi_diagram;

public:

    FieldAnalyzer();

    void reset() {
        M_update_time.assign( 0, 0 );
        M_can_shoot_angle_thr = -1.0;
        M_all_players_voronoi_diagram.clear();
        M_teammates_voronoi_diagram.clear();
        M_pass_voronoi_diagram.clear();
    }

    const VoronoiDiagram & allPlayersVoronoiDiagram() const
      {
          return M_all_players_voronoi_diagram;
      }

    const VoronoiDiagram & teammatesVoronoiDiagram() const
      {
          return M_teammates_voronoi_diagram;
      }

    const VoronoiDiagram & passVoronoiDiagram() const
      {
          return M_pass_voronoi_diagram;
      }

    void update( const WorldModel & wm );


private:

    void updateVoronoiDiagram( const WorldModel & wm );

    void writeDebugLog();

private:
    /*!
      \brief get cross point of ball and field side line or goal line
      \param ball_from curent ball point
      \param ball_to feature ball point
      \param p1 point on line
      \param p2 point on line
      \param field_back_offset distance from line
     */
    static
    Vector2D get_ball_field_line_cross_point( const Vector2D & ball_from,
                                                    const Vector2D & ball_to,
                                                    const Vector2D & p1,
                                                    const Vector2D & p2,
                                                    const double field_back_offset );

public:
    static
    int estimate_min_reach_cycle( const Vector2D & player_pos,
                                  const double & player_speed_max,
                                  const Vector2D & target_point,
                                  const AngleDeg & target_move_angle );

    static
    double estimate_virtual_dash_distance( const AbstractPlayerObject * player );

    static
    int predict_player_turn_cycle( const PlayerType * player_type,
                                   const AngleDeg & player_body,
                                   const double & player_speed,
                                   const double & target_dist,
                                   const AngleDeg & target_angle,
                                   const double & dist_thr,
                                   const bool use_back_dash );

    static
    int predict_self_reach_cycle( const WorldModel & wm,
                                  const Vector2D & target_point,
                                  const double & dist_thr,
                                  const int wait_cycle,
                                  const bool save_recovery,
                                  StaminaModel * stamina );

    /*!
      \param dist_thr kickable_area or catchable_area
      \param penalty_distance result of estimate_virtual_dash_distance()
      \param wait_cycle penalty of kick, tackle or observation delay.
     */
    static
    int predict_player_reach_cycle( const AbstractPlayerObject * player,
                                    const Vector2D & target_point,
                                    const double & dist_thr,
                                    const double & penalty_distance,
                                    const int body_count_thr,
                                    const int default_n_turn,
                                    const int wait_cycle,
                                    const bool use_back_dash );
    static
    int predict_kick_count( const WorldModel & wm,
                            const AbstractPlayerObject * kicker,
                            const double & first_ball_speed,
                            const AngleDeg & ball_move_angle );

    /*!
      \brief get predict ball position, if ball shall be out of field,
      returns cross point with side line or goal line. if specifys
      field_back_offset, returns back of cross point.
      \param wm world model
      \param predict_step max time for prediction
      \param field_back_offset distance from line
      \return position of ball
     */
    static
    Vector2D get_field_bound_predict_ball_pos( const WorldModel & wm,
                                                     const int predict_step,
                                                     const double field_back_offset );

    static
    bool can_shoot_from( const bool is_self,
                         const Vector2D & pos,
                         const AbstractPlayerObject::Cont & opponents,
                         const int valid_opponent_threshold,
                         const WorldModel & wm );

    static
    bool opponent_can_shoot_from( const Vector2D & pos,
                                  const AbstractPlayerObject::Cont & teammates,
                                  const int valid_teammate_threshold,
                                  const ServerParam & SP,
                                  const double shoot_dist_threshold = -1.0,
                                  const double shoot_angle_threshold = -1.0,
                                  const double teammate_dist_threshold = -1.0,
                                  double * max_angle_diff_result = static_cast< double * >( 0 ),
                                  const bool calculate_detail = false );

    static
    Vector2D get_our_team_near_goal_post_pos( const Vector2D & point, const ServerParam & SP );

    static
    Vector2D get_our_team_far_goal_post_pos( const Vector2D & point, const ServerParam & SP );

    static
    Vector2D get_opponent_team_near_goal_post_pos( const Vector2D & point, const ServerParam & SP );

    static
    Vector2D get_opponent_team_far_goal_post_pos( const Vector2D & point, const ServerParam & SP );

    static
    double get_dist_from_our_near_goal_post( const Vector2D & point, const ServerParam & SP );

    static
    double get_dist_from_opponent_near_goal_post( const Vector2D & point, const ServerParam & SP );

    static
    bool is_ball_moving_to_our_goal( const Vector2D & ball_pos,
                                     const Vector2D & ball_vel,
                                     const double & post_buffer,
                                     const ServerParam & SP );

    static
    int get_pass_count( const PredictState & state,
                        const PassChecker & pass_checker,
                        const double first_ball_speed,
                        int max_count = -1 );

    static
    const AbstractPlayerObject * get_blocker( const WorldModel & wm,
                                                    const Vector2D & opponent_pos );

    static
    const AbstractPlayerObject * get_blocker( const WorldModel & wm,
                                                    const Vector2D & opponent_pos,
                                                    const Vector2D & base_pos );

public:
    static
    bool to_be_final_action( const PredictState & state );

    static
    bool to_be_final_action( const WorldModel & wm );

private:
    static
    bool to_be_final_action( const Vector2D & ball_pos,
                             const double their_defense_player_line_x );
};


/*-------------------------------------------------------------------*/
/*!

 */
inline
int
FieldAnalyzer::estimate_min_reach_cycle( const Vector2D & player_pos,
                                         const double & player_speed_max,
                                         const Vector2D & target_first_point,
                                         const AngleDeg & target_move_angle )
{
    Vector2D target_to_player = ( player_pos - target_first_point ).rotatedVector( -target_move_angle );
    return ( target_to_player.x < -1.0
             ? -1
             : std::max( 1, static_cast< int >( std::floor( target_to_player.absY() / player_speed_max ) ) ) );
}

} // namespace lisan_al_gaib::agent::iso
#endif
