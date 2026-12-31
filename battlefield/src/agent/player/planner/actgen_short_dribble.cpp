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

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "actgen_short_dribble.hpp"

#include "short_dribble_generator.hpp"

#include "action_state_pair.hpp"
#include "predict_state.hpp"
#include "world_model.hpp"
#include "iso_common.hpp"

#include "iso_context.hpp"

namespace lisan_al_gaib::agent::iso {
/*-------------------------------------------------------------------*/
/*!

 */
void
ActGen_ShortDribble::generate( std::vector< ActionStatePair > * result,
                               const PredictState & state,
                               const WorldModel & wm,
                               const std::vector< ActionStatePair > & path ) const
{
    // generate only first actions
    if ( ! path.empty() )
    {
        return;
    }

    //
    // check game mode
    //
    if ( state.gameMode().type() != GameMode::PlayOn
         && ! state.gameMode().isPenaltyKickMode() )
    {
        return;
    }

    //
    // get dribble table
    //
    const std::vector< CooperativeAction::Ptr > &
        cont = (*wm.ctx().short_dribble_generator).courses( wm );


    //
    // add dribble candidates
    //
    const std::vector< CooperativeAction::Ptr >::const_iterator end = cont.end();
    for ( std::vector< CooperativeAction::Ptr >::const_iterator act = cont.begin();
          act != end;
          ++act )
    {
        result->push_back( ActionStatePair( *act,
                                            new PredictState( state,
                                                              (*act)->durationStep() + 3,
                                                              (*act)->targetPlayerUnum(),
                                                              (*act)->targetPoint() ) ) );
    }
}

} // namespace lisan_al_gaib::agent::iso
