// -*-c++-*-

/*!
  \file player_object.h
  \brief player object class Header File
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

#ifndef RCSC_PLAYER_PLAYER_OBJECT_H
#define RCSC_PLAYER_PLAYER_OBJECT_H

#include "abstract_player_object.hpp"

#include "localization.hpp"
// fullstate removed (E1)

#include <rcsc/geom/vector_2d.h>
#include <rcsc/geom/angle_deg.h>
#include <rcsc/types.h>

#include <vector>
#include <list>

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {

/*!
  \class PlayerObject
  \brief observed player object class
*/
class PlayerObject
    : public AbstractPlayerObject {
public:

    //! type of the player object instance container
    using List = std::list< PlayerObject >;

    //! type of the player object pointer container
    using Cont = std::vector< const PlayerObject * >;


private:
    //! validation count threshold value for M_pos and M_rpos
    int M_pos_count_thr{ 30 };
    //! validation count threshold value for M_vel
    int M_vel_count_thr{ 5 };
    //! validation count threshold value for M_body and M_face
    int M_face_count_thr{ 2 };

    int M_ghost_count; //!< count that this object is recognized as a ghost object.
    int M_tackle_count; //!< time count since the last tackle observation

public:

    /*!
      \brief initialize member variables.
    */
    explicit PlayerObject( const PlayerRuntimeCtx * ctx = nullptr,
                           int id = 0 );

    /*!
      \brief initialize member variables using observed info
      \param side analyzed side info
      \param p analyzed seen player info
    */
    PlayerObject( const SideID side,
                  const Localization::PlayerT & p,
                  const PlayerRuntimeCtx * ctx = nullptr,
                  int id = 0 );

    /*!
      \brief destructor. nothing to do
    */
    ~PlayerObject()
    { }

    void setCountThr( const int pos_thr,
                      const int vel_thr,
                      const int face_thr )
    {
        M_pos_count_thr = pos_thr;
        M_vel_count_thr = vel_thr;
        M_face_count_thr = face_thr;
    }

    //
    // overrided methods
    //

    /*!
      \brief check if this player is ghost object or not
      \return true if this player may be ghost object
    */
    bool isGhost() const override
    {
        return M_ghost_count > 0;
    }

    /*!
      \brief get the count of ghost check
      \return count of ghost check
    */
    int ghostCount() const override
    {
        return M_ghost_count;
    }

    /*!
      \brief check if player is tackling
      \return true if tackle accuracy is less than tackle cycles in ServerParam
    */
    bool isTackling() const override;

    //
    // normal methods
    //

    /*!
      \brief get tackling status accuracy
      \return count from last observation
    */
    int tackleCount() const
    {
        return M_tackle_count;
    }

    /*!
      \brief velify global position accuracy
      \return true if position has enough accuracy
    */
    bool posValid() const
    {
        return M_pos_count < M_pos_count_thr;
    }

    /*!
      \brief verify velocity accuracy
      \return true if accuracy  has enough accuracy
    */
    bool velValid() const
    {
        return M_vel_count < M_vel_count_thr;
    }

    /*!
      \brief verify angle accuracy
      \return true if angle has enoubh accuracy
    */
    bool bodyValid() const
    {
        return M_body_count < M_face_count_thr;
    }

    /*!
      \brief verify angle accuracy
      \return true if angle has enoubh accuracy
    */
    bool faceValid() const
    {
        return M_face_count < M_face_count_thr;
    }

    // ------------------------------------------
    /*!
      \brief update status only with intenal info
    */
    void update();

    /*!
      \brief increment ghost count
    */
    void setGhost()
    {
        ++M_ghost_count;
    }

    /*!
      \brief set player's team info
      \param side player's team side
      \param unum player's uniform number
      \param goalie goalie flag
    */
    void setTeam( const SideID side,
                  const int unum,
                  const bool goalie )
    {
        M_side = side;
        M_unum = unum;
        M_goalie = goalie;
    }

    /*!
      \brief update status using localized player info
      \param side analyzed side info
      \param p localized player info
    */
    void updateBySee( const SideID side,
                      const Localization::PlayerT & p );

    // fullstate update removed (E1)

    /*!
      \brief update staus using heard info
      \param heard_side heard side info
      \param heard_unum heard uniform number
      \param goalie update goalie info, only if this value is true.
      \param heard_pos heard global position
    */
    void updateByHear( const SideID heard_side,
                       const int heard_unum,
                       const bool goalie,
                       const Vector2D & heard_pos );

    /*!
      \brief update staus using heard info
      \param heard_side heard side info
      \param heard_unum heard uniform number
      \param goalie update goalie info, only if this value is true.
      \param heard_pos heard global position
      \param heard_body heard body angle
    */
    void updateByHear( const SideID heard_side,
                       const int heard_unum,
                       const bool goalie,
                       const Vector2D & heard_pos,
                       const double heard_body );

    /*!
      \brief update status related to other objects
      \param self self position
      \param ball ball position

      This method is called just before decide action
    */
    void updateSelfBallRelated( const Vector2D & self,
                                const Vector2D & ball );

    /*!
      \brief set collision effect to player's velocity
    */
    void setCollisionEffect();

    /*!
      \brief reset accuracy info
    */
    void forget();

};

}

#endif
