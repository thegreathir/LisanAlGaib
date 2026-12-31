// -*-c++-*-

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

#ifndef RCSC_PLAYER_FIELD_EVALUATOR_H
#define RCSC_PLAYER_FIELD_EVALUATOR_H

/////////////////////////////////////////////////////////////////////

#include "cooperative_action.hpp"
#include "predict_state.hpp"
#include "action_state_pair.hpp"

#include "world_model.hpp"

#include <memory>
#include <vector>

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {

/*!
  \class FieldEvaluator
  \brief abstract field evaluator function object class
*/
class FieldEvaluator {
public:

    typedef std::shared_ptr< FieldEvaluator > Ptr; //!< pointer type alias
    typedef std::shared_ptr< const FieldEvaluator > ConstPtr; //!< const pointer type alias

protected:
    /*!
      \brief protected constructor to inhibit instantiation of this class
     */
    FieldEvaluator()
      { }

public:
    /*!
      \brief virtual destructor
     */
    virtual
    ~FieldEvaluator()
      { }

    /*!
      \brief evaluation function
      \return evaluation value of world model
     */
    virtual
    double operator() ( const PredictState & state,
                        const std::vector< ActionStatePair > & path ) const = 0;
};

} // namespace lisan_al_gaib::agent::iso
#endif
