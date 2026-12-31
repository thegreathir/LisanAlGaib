// -*-c++-*-

/*!
  \file sample_communication.h
  \brief sample communication planner Header File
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

#ifndef SAMPLE_COMMUNICATION_H
#define SAMPLE_COMMUNICATION_H

#include "communication.hpp"

#include <rcsc/game_time.h>
#include <rcsc/types.h>

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {


class WorldModel;


class SampleCommunication
    : public Communication {
private:

    int M_current_sender_unum;
    int M_next_sender_unum;
    GameTime M_ball_send_time;
    GameTime M_teammate_send_time[12];
    GameTime M_opponent_send_time[12];

public:

    SampleCommunication();
    ~SampleCommunication();

    virtual
    bool execute( PlayerAgent * agent );

    int currentSenderUnum() const { return M_current_sender_unum; }

    int nextSenderUnum() const { return M_next_sender_unum; }

private:
    void updateCurrentSender( const PlayerAgent * agent );

    void updatePlayerSendTime( const WorldModel & wm,
                               const SideID side,
                               const int unum );

    bool shouldSayBall( const PlayerAgent * agent );
    bool shouldSayOpponentGoalie( const PlayerAgent * agent );
    bool goalieSaySituation( const PlayerAgent * agent );

    bool sayBallAndPlayers( PlayerAgent * agent );
    bool sayBall( PlayerAgent * agent );
    bool sayPlayers( PlayerAgent * agent );
    bool sayGoalie( PlayerAgent * agent );

    bool sayIntercept( PlayerAgent * agent );
    bool sayOffsideLine( PlayerAgent * agent );
    bool sayDefenseLine( PlayerAgent * agent );

    bool sayOpponents( PlayerAgent * agent );
    bool sayTwoOpponents( PlayerAgent * agent );
    bool sayThreeOpponents( PlayerAgent * agent );

    bool saySelf( PlayerAgent * agent );

    bool sayStamina( PlayerAgent * agent );
    bool sayRecovery( PlayerAgent * agent );

    void attentiontoSomeone( PlayerAgent * agent );
};

} // namespace lisan_al_gaib::agent::iso
#endif
