// -*-c++-*-

/*!
  \file body_advance_ball2009.h
  \brief kick the ball to a forward direction
*/

/*
 *Copyright:

 Copyright (C) Hidehisa AKIYAMA

 This code is free software; you can redistribute it and/or
 modify it under the terms of the GNU Lesser General Public
 License as published by the Free Software Foundation; either
 version 2.1 of the License, or (at your option) any later version.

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

#ifndef RCSC_ACTION_BODY_ADVANCE_BALL_2009_H
#define RCSC_ACTION_BODY_ADVANCE_BALL_2009_H

#include "soccer_action.hpp"
#include <rcsc/geom/angle_deg.h>
#include <rcsc/game_time.h>

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {

/*!
  \class Body_AdvanceBall2009
  \brief kick the ball to a forward direction
 */
class Body_AdvanceBall2009
    : public BodyAction {
private:
    // state migrated to wm.ctx().caches.advance_ball_*

public:
    /*!
      \brief accessible from global.
     */
    Body_AdvanceBall2009()
      { }

    /*!
      \brief execute action
      \param agent pointer to the agent itself
      \return true if action is performed
     */
    bool execute( PlayerAgent * agent );

private:

    /*!
      \brief calculate best kick angle
      \param agent const pointer to the agent itself
      \return calculated result
     */
    AngleDeg getBestAngle( const PlayerAgent * agent );
};

} // namespace lisan_al_gaib::agent::iso
#endif
