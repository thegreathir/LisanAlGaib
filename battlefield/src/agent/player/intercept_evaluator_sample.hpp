// -*-c++-*-

/*
 *Copyright:

 Copyright (C) Hidehisa Akiyama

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

#ifndef INTERCEPT_EVALUATOR_SAMPLE_H
#define INTERCEPT_EVALUATOR_SAMPLE_H

#include "basic_actions/intercept_evaluator.hpp"

#include <rcsc/geom/vector_2d.h>

#include "iso_common.hpp"

namespace lisan_al_gaib::agent::iso {

/*!
  \class InterceptEvaluatorSample
  \brief evaluator function class
 */
class InterceptEvaluatorSample
    : public InterceptEvaluator {
private:
    int M_count ;

public:

    InterceptEvaluatorSample();

    ~InterceptEvaluatorSample();


    virtual
    double evaluate( const WorldModel & wm,
                     const Intercept & action,
                     const bool save_recovery ) override;
private:
    void addShootSpotValue( const Vector2D & ball_pos,
                            double * value );

    void addOpponentStepValue(  const WorldModel & wm,
                                const Vector2D & ball_pos,
                                const Intercept & action,
                                double * value );

    void addTeammateStepValue( const WorldModel & wm,
                               const Vector2D & ball_pos,
                               const Intercept & action,
                               double * value );

    void addTurnPenalty( const WorldModel & wm,
                         const Intercept & action,
                         double * value );

    void addMoveDistPenalty( const WorldModel & wm,
                             const Vector2D & ball_pos,
                             const Intercept & action,
                             double * value );

    void addBallDistPenalty( const WorldModel & wm,
                             const Intercept & action,
                             double * value );

    void addStaminaPenalty( const WorldModel & wm,
                            const Intercept & action,
                            double * value );

    void addBallSpeedPenalty( const WorldModel & wm,
                              const Vector2D & ball_pos,
                              const Intercept & action,
                              double * value );
};
} // namespace lisan_al_gaib::agent::iso
#endif
