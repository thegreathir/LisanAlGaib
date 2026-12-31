// -*-c++-*-

/*!
  \file action_chain_holder.h
  \brief holder of calculated chain action Header File
*/

/*
 *Copyright:

 Copyright (C) Hiroki SHIMORA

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

#ifndef ACTION_CHAIN_HOLDER_H
#define ACTION_CHAIN_HOLDER_H


class WorldModel;


#include "action_chain_graph.hpp"
#include "field_evaluator.hpp"
#include "action_generator.hpp"

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {

class ActionChainHolder {

private:
    ActionChainGraph::Ptr M_graph;
    FieldEvaluator::ConstPtr M_evaluator;
    ActionGenerator::ConstPtr M_generator;

    GameTime M_update_time{ 0, 0 };
    FieldEvaluator::ConstPtr M_update_evaluator;
    ActionGenerator::ConstPtr M_update_generator;

    ActionChainHolder( const ActionChainHolder & ) = delete;
    const ActionChainHolder & operator=( const ActionChainHolder & ) = delete;

public:
    ActionChainHolder();

    void reset() {
        M_graph.reset();
        M_evaluator.reset();
        M_generator.reset();
        M_update_time.assign( 0, 0 );
        M_update_evaluator.reset();
        M_update_generator.reset();
    }


public:
    void setFieldEvaluator( const FieldEvaluator::ConstPtr & evaluator );
    void setActionGenerator( const ActionGenerator::ConstPtr & generator );

    FieldEvaluator::ConstPtr fieldEvaluator() const;
    ActionGenerator::ConstPtr actionGenerator() const;

    void update( const WorldModel & wm );

    const ActionChainGraph & graph() const;
};

} // namespace lisan_al_gaib::agent::iso
#endif
