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

#ifndef NECK_TURN_TO_RECEIVER_H
#define NECK_TURN_TO_RECEIVER_H

#include "soccer_action.hpp"

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {

class ActionChainGraph;

class Neck_TurnToReceiver
    : public NeckAction {
private:
    const ActionChainGraph & M_chain_graph;

public:

    Neck_TurnToReceiver( const ActionChainGraph & chain_graph );

    bool execute( PlayerAgent * agent );

    NeckAction * clone() const
      {
          return new Neck_TurnToReceiver( M_chain_graph );
      }

private:

    bool executeImpl( PlayerAgent * agent );
};

} // namespace lisan_al_gaib::agent::iso
#endif
