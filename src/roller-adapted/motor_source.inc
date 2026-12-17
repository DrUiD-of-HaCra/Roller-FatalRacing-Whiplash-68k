
// Interpolate the engine speed curve for this gear.
double calc_revs( tRevCurve *pRevs, int iGear, float fChg )
{
    tRevCurve *pCurrentGearCurve;
    double dDelta0;
    double dDelta1;
    double dDelta2;
    double dDelta3;
    double dLowInterp1;
    double dLowInterp2;
    double dHighInterp1;
    double dHighInterp2;
    double dHighInterp3;
    float fPower0;
    float fPower1;
    float fPower2;
    float fPower3;
    float fRPM0;
    float fRPM1;
    float fRPM2;
    float fRPM3;
    float fCalculatedResult;

    pCurrentGearCurve = &pRevs[iGear];             // Get pointer to power/RPM curve for specified gear
    fPower0 = pCurrentGearCurve->points[0].fPower; // Load power and RPM values
    fPower1 = pCurrentGearCurve->points[1].fPower;
    fPower2 = pCurrentGearCurve->points[2].fPower;
    fPower3 = pCurrentGearCurve->points[3].fPower;
    fRPM0 = pCurrentGearCurve->points[0].fRPM;
    fRPM1 = pCurrentGearCurve->points[1].fRPM;
    fRPM2 = pCurrentGearCurve->points[2].fRPM;
    fRPM3 = pCurrentGearCurve->points[3].fRPM;
    dDelta0 = fChg - fPower0; // Calculate delta values for quadratic interpolation
    dDelta1 = fChg - fPower1;
    dDelta2 = fChg - fPower2;
    dDelta3 = fChg - fPower3;
    if ( fChg < 0.0 || fChg >= ( double )fPower1 )
    {
        if ( fChg >= ( double )fPower3 )
        {
            fCalculatedResult = 1.0; // High RPM range: return maximum value
        }
        else
        {
            dHighInterp1 = ( fPower1 - fPower2 ) *
                           ( fPower1 - fPower3 ); // Mid RPM range: quadratic interpolation between points 1-3
            dHighInterp2 = ( fPower2 - fPower1 ) * ( fPower2 - fPower3 );
            dHighInterp3 = ( fPower3 - fPower1 ) * ( fPower3 - fPower2 );
            fCalculatedResult =
                ( float )( dDelta2 * dDelta3 * fRPM1 / dHighInterp1 + dDelta1 * dDelta3 * fRPM2 / dHighInterp2 +
                           dDelta1 * dDelta2 * fRPM3 /
                               dHighInterp3 ); // Complete quadratic interpolation using all three points
        }
    }
    else
    {
        dLowInterp1 = ( fPower0 - fPower1 ) * fPower0; // Low RPM range: quadratic interpolation between points 0-1
        dLowInterp2 = ( fPower1 - fPower0 ) * fPower1;
        fCalculatedResult =
            ( float )( dDelta1 * fChg * fRPM0 / dLowInterp1 +
                       dDelta0 * fChg * fRPM1 /
                           dLowInterp2 ); // Calculate interpolated value using quadratic formula for low range
    }

    // clamp result to between 0.0 and 1.0
    if ( fCalculatedResult < 0.0 ) // Clamp result to valid range [0.0, 1.0]
        fCalculatedResult = 0.0;
    if ( fCalculatedResult > 1.0 )
        return 1.0;
    return fCalculatedResult;
}

// Look up engine power at the specified RPM ratio.
double calc_pow( int iCarDesignIdx, int iCurrentGear, float fRPMRatio )
{
    tRevCurve *pfRevData;
    double dLowInterp1;
    double dLowInterp2;
    double dLowCoeffA;
    double dLowCoeffB;
    double dHighInterp1;
    double dHighInterp2;
    double dHighInterp3;
    double dHighCoeffA;
    double dHighCoeffB; // rtt
    float fPower0;
    float fPower1;
    float fPower2;
    float fPower3;
    float fRPM0;
    float fRPM1;
    float fRPM2;
    float fRPM3;
    float fCalculatedPower;

    pfRevData = CarEngines.engines[iCarDesignIdx].pRevs; // Get pointer to power/RPM curve data for this car and gear
    fPower0 =
        pfRevData[iCurrentGear].points[0].fPower; // Load 4 power values and 4 RPM points for power curve interpolation
    fPower1 = pfRevData[iCurrentGear].points[1].fPower;
    fPower2 = pfRevData[iCurrentGear].points[2].fPower;
    fPower3 = pfRevData[iCurrentGear].points[3].fPower;
    fRPM0 = pfRevData[iCurrentGear].points[0].fRPM;
    fRPM1 = pfRevData[iCurrentGear].points[1].fRPM;
    fRPM2 = pfRevData[iCurrentGear].points[2].fRPM;
    fRPM3 = pfRevData[iCurrentGear].points[3].fRPM;
    if ( fRPMRatio < 0.0 || fRPMRatio >= ( double )fRPM1 )
    {
        if ( fRPMRatio >= ( double )fRPM3 )
        {
            fCalculatedPower = fPower3; // High RPM range: use maximum power value
        }
        else
        {
            dHighInterp1 = ( fPower1 - fPower2 ) *
                           ( fPower1 - fPower3 ); // Mid RPM range: quadratic interpolation between points 1-3
            dHighInterp2 = ( fPower2 - fPower1 ) * ( fPower2 - fPower3 );
            dHighInterp3 = ( fPower3 - fPower1 ) * ( fPower3 - fPower2 );
            dHighCoeffA = fRPM1 / dHighInterp1 + fRPM2 / dHighInterp2 + fRPM3 / dHighInterp3;
            dHighCoeffB = -( fPower2 + fPower3 ) * fRPM1 / dHighInterp1 - ( fPower1 + fPower3 ) * fRPM2 / dHighInterp2 -
                          ( fPower1 + fPower2 ) * fRPM3 / dHighInterp3;
            fCalculatedPower =
                ( float )( ( sqrt( dHighCoeffB * dHighCoeffB -
                                   ( fPower2 * fPower3 * fRPM1 / dHighInterp1 +
                                     fPower1 * fPower3 * fRPM2 / dHighInterp2 +
                                     fPower1 * fPower2 * fRPM3 / dHighInterp3 - fRPMRatio ) *
                                       dHighCoeffA * 4.0 ) -
                             dHighCoeffB ) /
                           ( dHighCoeffA * 2.0 ) ); // Solve complex quadratic equation for mid-range power
        }
    }
    else
    {
        dLowInterp1 = ( fPower0 - fPower1 ) * fPower0; // Low RPM range: quadratic interpolation between points 0-1
        dLowInterp2 = ( fPower1 - fPower0 ) * fPower1;
        dLowCoeffA = fRPM0 / dLowInterp1 + fRPM1 / dLowInterp2;
        dLowCoeffB = -fPower1 * fRPM0 / dLowInterp1 - fPower0 * fRPM1 / dLowInterp2;
        fCalculatedPower = ( float )( ( sqrt( dLowCoeffB * dLowCoeffB - -fRPMRatio * dLowCoeffA * 4.0 ) - dLowCoeffB ) /
                                      ( dLowCoeffA * 2.0 ) ); // Solve quadratic equation using quadratic formula
    }
    if ( fCalculatedPower < 0.0 ) // Clamp power output to valid range [0, 1024]
        fCalculatedPower = 0.0;
    if ( fCalculatedPower > 1024.0 )
        return 1024.0;
    return fCalculatedPower;
}

// Convert engine speed across a gear change.
double change_gear( int iCurrentGear, int iNextGear, tCar *pCar, int iCarDesignIdx )
{
    float fCalculatedPower;
    float fAdjustedSpeed;
    float fHealthFactor;
    float fSpeedRatio;

    fHealthFactor =
        ( pCar->fHealth + 34.0f ) * 0.01f; // Calculate health factor (0-1) based on car damage, capped at 1.0
    if ( fHealthFactor > 1.0 )
        fHealthFactor = 1.0;
    fAdjustedSpeed = ( float )fabs( pCar->fFinalSpeed ) /
                     fHealthFactor; // Get current speed adjusted by health factor (damaged cars perform worse)
    if ( iNextGear < 0 )            // Clamp negative gear to 0 for power curve lookup (reverse uses gear 0 data)
        iNextGear = 0;
    fSpeedRatio =
        fAdjustedSpeed / CarEngines.engines[iCarDesignIdx]
                             .pSpds[iNextGear]; // Calculate speed ratio: current speed vs max speed for target gear
    if ( fSpeedRatio > 1.0 )                    // Clamp speed ratio to 1.0 (can't exceed gear's max RPM)
        fSpeedRatio = 1.0;
    fCalculatedPower = ( float )calc_pow(
        iCarDesignIdx, iNextGear, fSpeedRatio ); // Calculate power output for target gear at current speed ratio
    if ( player1_car == pCar->iDriverIdx &&
         !DriveView[0] )                          // Play gear shift sound for human players (not in cockpit view)
        sfxsample( SOUND_SAMPLE_GRSHIFT, 12000 ); // SOUND_SAMPLE_GRSHIFT
    if ( player2_car == pCar->iDriverIdx && !DriveView[0] )
        sfxsample( SOUND_SAMPLE_GRSHIFT, 12000 ); // SOUND_SAMPLE_GRSHIFT
    return fCalculatedPower;                      // Return calculated power for the gear change
}

// Apply the requested throttle to the current engine state.
void SetEngine( tCar *pCar, float fThrottle )
{
    int byCarDesignIdx;
    float *pSpds;
    int iNumGears;
    double dThrottleRatio;
    double dCalculatedPower;
    int iCurrentGear;
    int iGearTableIdx;
    float *pfCurrentGearSpd;
    double dFinalSpeed;
    float fReverseRatio;
    float *pfSpeedsArray;
    float fReverseSpeed;
    float fHealthFactor;
    int iMaxGearIdx;
    tCarEngine *pEngineData;
    float fGearShiftFlag;
    float fCurrentPower;
    float fAdjustedThrottle;
    float fSpeedRatio;
    float fLoopExitFlag;

    fHealthFactor =
        ( pCar->fHealth + 34.0f ) * 0.01f; // Calculate health factor (0-1) based on car health, capped at 1.0
    if ( fHealthFactor > 1.0 )
        fHealthFactor = 1.0;
    byCarDesignIdx = pCar->byCarDesignIdx;
    pCar->fSpeedOverflow = 0.0;
    pEngineData = &CarEngines.engines[byCarDesignIdx]; // Get engine data for this car design
    pSpds = pEngineData->pSpds;
    iNumGears = pEngineData->iNumGears;
    pfSpeedsArray = pSpds;
    if ( fThrottle >= 0.5 ) // Forward throttle - calculate gear and power
    {
        iCurrentGear = 0;
        fLoopExitFlag = 0.0;
        fAdjustedThrottle = fThrottle / fHealthFactor; // Adjust throttle by health factor
        do
        {
            if ( fAdjustedThrottle > ( double )*pSpds )
            {
                ++iCurrentGear;
                ++pSpds;
                if ( iCurrentGear != iNumGears )
                    continue;
            }
            fLoopExitFlag = -1.0;
        } while ( fabs( fLoopExitFlag ) == 0 ); // Find appropriate gear for current throttle
        //} while ((LODWORD(fLoopExitFlag) & 0x7FFFFFFF) == 0);// Find appropriate gear for current throttle
        if ( iCurrentGear < iNumGears )
        {
            fSpeedRatio = fAdjustedThrottle / *pSpds;
        }
        else
        {
            iCurrentGear = iNumGears - 1;
            fAdjustedThrottle = pfSpeedsArray[iNumGears - 1];
            fSpeedRatio = 1.0;
        }
        fGearShiftFlag = 0.0;
        iMaxGearIdx = iNumGears - 1;
        iGearTableIdx = 2 * iCurrentGear;
        pfCurrentGearSpd = &pfSpeedsArray[iCurrentGear];
        fCurrentPower =
            ( float )calc_pow( byCarDesignIdx, iCurrentGear, fSpeedRatio ); // Calculate power for current gear/throttle
        while ( iCurrentGear < iMaxGearIdx )                                // Check if car can upshift to higher gears
        {
            //if ((LODWORD(fGearShiftFlag) & 0x7FFFFFFF) != 0)
            if ( fabs( fGearShiftFlag ) > FLT_EPSILON )
                break;
            if ( ( double )pEngineData->pChgs[iGearTableIdx] * 1.2 >= fCurrentPower )
            {
                fGearShiftFlag = -1.0;
            }
            else
            {
                fSpeedRatio = fAdjustedThrottle / pfCurrentGearSpd[1];
                iGearTableIdx += 2;
                ++iCurrentGear;
                ++pfCurrentGearSpd;
                fCurrentPower = ( float )calc_pow( byCarDesignIdx, iCurrentGear, fSpeedRatio );
            }
        }
        pCar->fPower = fCurrentPower;
        pCar->fRPMRatio = fSpeedRatio;
        dFinalSpeed = fSpeedRatio * pfSpeedsArray[iCurrentGear] * fHealthFactor;
        pCar->fBaseSpeed = ( float )dFinalSpeed;
        pCar->byGearAyMax = iCurrentGear;
        pCar->fSpeedOverflow = fThrottle - ( float )dFinalSpeed;
    }
    else if ( fabs( fThrottle ) >= 0.5 ) // Reverse throttle - calculate reverse power and speed
    {
        pCar->byGearAyMax = -2;
        fReverseSpeed = *pSpds * fHealthFactor;
        fThrottle = -fThrottle;
        //HIBYTE(fThrottle) ^= 0x80u;
        if ( fThrottle <= ( double )fReverseSpeed )
        {
            dThrottleRatio = fThrottle / fReverseSpeed;
            pCar->fSpeedOverflow = 0.0;
            fReverseSpeed = fThrottle;
            fReverseRatio = ( float )dThrottleRatio;
        }
        else
        {
            fReverseRatio = 1.0;
            pCar->fSpeedOverflow = fReverseSpeed - fThrottle;
        }
        pCar->fBaseSpeed = -fReverseSpeed;
        dCalculatedPower = calc_pow( byCarDesignIdx, 0, fReverseRatio );
        pCar->fRPMRatio = fReverseRatio;
        pCar->fPower = ( float )dCalculatedPower;
    }
    else
    {
        pCar->byGearAyMax = 0; // Neutral/idle - zero all engine output values
        pCar->fPower = 0.0;
        pCar->fRPMRatio = 0.0;
        pCar->fBaseSpeed = 0.0;
        pCar->fSpeedOverflow = 0.0;
        pCar->fFinalSpeed = 0.0;
    }
    pCar->fFinalSpeed = pCar->fBaseSpeed + pCar->fSpeedOverflow; // Final speed = base speed + speed overflow
}

// Apply power and update the automatic transmission.
void Accelerate( tCar *pCar )
{                      // Set car complexity factor: 2.0 for advanced cars, 1.0 for simple cars
    int iCarDesignIdx; // ebp
    tCarEngine *pEngineData;
    int nCurrChunk;
    int iNextChunk;
    tData *pTrackData;
    tTrackInfo *pTrackInfo;
    int iDriverIdx;
    double dDownshiftPower;
    double dUpshiftPower;
    double dCalculatedRPMRatio;
    int iPitchDelta; // ebp
    int iMaxPitchOffset_1;
    int iPitchDynamicOffset;
    int iMaxPitchOffset;
    int iOldPitchOffset;
    double dPitchDecay;
    int iPitchDeltaNormal;
    int iMaxPitchNormal; // ebp
    double dMaxRPMChange;
    float fUpshiftSpeed;
    float fNegHealthFactor;
    float fTrackHalfWidth;
    float fDownshiftThreshold;
    float fAdjustedGravity;
    float fPitchDecayAmount;
    int iGearChanged;
    float *pSpds;
    float fCarComplexityFactor;
    float fGravityFactor;
    float fNewRPMRatio;
    float fCalculatedBaseSpeed;
    float fRPMRatioChange;
    float fHealthFactor;
    float fPower;
    int iGearAyMax;
    int iChunkIdx;

    // TEX_OFF_ADVANCED_CARS
    if ( ( textures_off & TEX_OFF_ADVANCED_CARS ) != 0 )
        fCarComplexityFactor = 2.0;
    else
        fCarComplexityFactor = 1.0;
    pCar->byAccelerating = -1; // Initialize acceleration state and gear change flag
    iGearChanged = 0;
    if ( pCar->byThrottlePressed &&
         !pCar->byEngineStartTimer ) // Check if car can accelerate (throttle pressed and not crashed)
    {
        fHealthFactor =
            ( pCar->fHealth + 34.0f ) * 0.01f; // Calculate health factor (0-1) based on car damage, capped at 1.0
        iCarDesignIdx = pCar->byCarDesignIdx;
        pCar->iEngineState = 10;
        pEngineData = &CarEngines.engines[iCarDesignIdx];
        if ( fHealthFactor > 1.0 )
            fHealthFactor = 1.0;
        fPower = pCar->fPower;
        iGearAyMax = ( char )pCar->byGearAyMax;
        if ( pCar->fRPMRatio >= 1.0 ) // Check for redline condition (RPM ratio >= 1.0)
        {
            pCar->fWheelSpinFactor = 1.0; // Redline: limit acceleration and apply engine damage for over-revving
            if ( pEngineData->iNumGears - 1 > iGearAyMax && iGearAyMax >= 0 ||
                 iGearAyMax == -2 && pCar->fFinalSpeed > 0.0 )
                dodamage( pCar, 0.02f );
        }
        else
        {
            nCurrChunk = pCar->nCurrChunk;
            if ( nCurrChunk == -1 ) // Off-track: apply high acceleration bonus and reduced wheel spin
            {
                pCar->fWheelSpinFactor = 20.0f;
                fPower = fPower + 32.0f;
            }
            else
            {
                iNextChunk = nCurrChunk + 1; // On-track: calculate track physics effects (banking, gravity)
                if ( iNextChunk == TRAK_LEN )
                    iNextChunk ^= TRAK_LEN;
                iChunkIdx = pCar->nCurrChunk;
                pTrackData = &localdata[iChunkIdx];
                fTrackHalfWidth =
                    ( ( pCar->pos.fX + pTrackData->fTrackHalfLength ) * localdata[iNextChunk].fTrackHalfWidth -
                      ( pCar->pos.fX - pTrackData->fTrackHalfLength ) * localdata[iChunkIdx].fTrackHalfWidth ) /
                    ( pTrackData->fTrackHalfLength * 2.0f ); // Calculate interpolated track half-width at car position
                pTrackInfo = &TrackInfo[iChunkIdx];
                if ( pCar->pos.fY <=
                     ( double )
                         fTrackHalfWidth ) // Select banking angle based on car position (left/right/center of track)
                {
                    if ( -fTrackHalfWidth <= pCar->pos.fY )
                        fAdjustedGravity = pTrackData->gravity.fY;
                    else
                        fAdjustedGravity = pTrackData->gravity.fY * tcos[pTrackInfo->iRightBankAngle & 0x3FFF] -
                                           pTrackData->gravity.fZ * tsin[pTrackInfo->iRightBankAngle & 0x3FFF];
                }
                else
                {
                    fAdjustedGravity = pTrackData->gravity.fY * tcos[pTrackInfo->iLeftBankAngle & 0x3FFF] +
                                       pTrackData->gravity.fZ * tsin[pTrackInfo->iLeftBankAngle & 0x3FFF];
                }
                fGravityFactor = ( pTrackData->gravity.fX * tcos[pCar->nYaw] + fAdjustedGravity * tsin[pCar->nYaw] ) *
                                 2.0f; // Calculate gravity factor based on track inclination and car orientation
                fNegHealthFactor = -fHealthFactor;
                if ( fGravityFactor < ( double )fNegHealthFactor )
                    fGravityFactor = -fHealthFactor;
                iDriverIdx = pCar->iDriverIdx;
                if ( player1_car == iDriverIdx ||
                     player2_car == iDriverIdx ) // Apply different wheel spin factors for human vs AI players
                    pCar->fWheelSpinFactor = ( fGravityFactor + 1.0f ) * 6.0f;
                else
                    pCar->fWheelSpinFactor = 1.0;
                if ( cheat_control &&
                     iCarDesignIdx == 9 ) // Special acceleration bonuses: cheat mode, neutral gear, or race position
                {
                    fPower = fPower + 32.0f;
                }
                else if ( iGearAyMax == -1 )
                {
                    fPower = fCarComplexityFactor * 2.0f + fPower;
                }
                else if ( pCar->fTotalRaceTime >= 20.0f || human_control[pCar->iDriverIdx] || g_bAINoCheatStart )
                { // Last check added by ROLLER
                    fPower = ( fHealthFactor + fCarComplexityFactor + fGravityFactor ) * 0.5f + fPower;
                }
                else
                {
                    fPower = ( fHealthFactor + fCarComplexityFactor + fGravityFactor ) /
                                 ( float )( pCar->byRacePosition / 15 + 1 ) +
                             fPower;
                }
            }
        }
        if ( fPower >= 1024.0f ) // Clamp power output to maximum value (1023)
            fPower = 1023.0f;
        pSpds = pEngineData->pSpds;
        if ( iGearAyMax <= 0 )
            fDownshiftThreshold = 0.0f;
        else
            fDownshiftThreshold = pSpds[iGearAyMax - 1] * 0.5f;
        if ( fabs( pCar->fFinalSpeed / fHealthFactor ) < fDownshiftThreshold && human_control[pCar->iDriverIdx] != 2 &&
             iGearAyMax > 0 ) // Auto downshift: check if speed is too low for current gear
        {
            dDownshiftPower = change_gear( iGearAyMax, iGearAyMax - 1, pCar, iCarDesignIdx );
            --iGearAyMax;
            iGearChanged = -1;
            fPower = ( float )dDownshiftPower;
            pCar->byGearAyMax = iGearAyMax;
        }
        if ( pEngineData->iNumGears - 1 > iGearAyMax && iGearAyMax >= 0 && human_control[pCar->iDriverIdx] != 2 &&
             fPower > ( double )pEngineData->pChgs[2 * iGearAyMax] * 1.2 &&
             pCar->fRPMRatio >=
                 ( double )eng_chg_revs[12 * iCarDesignIdx +
                                        2 * iGearAyMax] ) // Auto upshift: check power, RPM, and speed thresholds
        {
            fUpshiftSpeed = pCar->fRPMRatio * pSpds[iGearAyMax] * fHealthFactor * 0.5f;
            if ( pCar->fFinalSpeed >= ( double )fUpshiftSpeed )
            {
                dUpshiftPower = change_gear( iGearAyMax, iGearAyMax + 1, pCar, iCarDesignIdx );
                pCar->byGearAyMax = ++iGearAyMax;
                fPower = ( float )dUpshiftPower;
                iGearChanged = -1;
            }
        }
        pCar->fPower = fPower; // Calculate new RPM ratio using calc_revs function
        if ( iGearAyMax < 0 )
            dCalculatedRPMRatio = calc_revs( pEngineData->pRevs, 0, fPower );
        else
            dCalculatedRPMRatio = calc_revs( pEngineData->pRevs, iGearAyMax, fPower );
        fNewRPMRatio = ( float )dCalculatedRPMRatio;
        fRPMRatioChange = fNewRPMRatio - pCar->fRPMRatio;
        if ( pCar->nCurrChunk != -1 && iCarDesignIdx != 9 &&
             iGearAyMax != -1 ) // Limit RPM ratio changes to realistic values when on track
        {
            if ( fRPMRatioChange <= 0.0f )
            {
                if ( fRPMRatioChange < -0.03f )
                    fRPMRatioChange = -0.029999999f;
            }
            else if ( fGravityFactor <= 0.0 )
            {
                if ( fRPMRatioChange > fCarComplexityFactor * 0.03f )
                    fRPMRatioChange = 0.029999999f;
            }
            else
            {
                dMaxRPMChange = fCarComplexityFactor * 0.03f + fGravityFactor * 0.02f;
                if ( fRPMRatioChange > dMaxRPMChange )
                    fRPMRatioChange = ( float )dMaxRPMChange;
            }
        }
        pCar->fRPMRatio = pCar->fRPMRatio + fRPMRatioChange;
        if ( iGearAyMax == -1 ) // Calculate base speed for different gear types
        {
            pCar->fBaseSpeed = 0.0;
        }
        else if ( iGearAyMax < 0 )
        {
            pCar->fBaseSpeed = -( *pSpds * fNewRPMRatio * fHealthFactor );
        }
        else
        {
            fCalculatedBaseSpeed = pSpds[iGearAyMax] * fNewRPMRatio * fHealthFactor;
            pCar->fBaseSpeed = fCalculatedBaseSpeed;
        }
        if ( iGearAyMax < 0 && !race_started ) // Reset speed overflow in reverse before race starts
            pCar->fSpeedOverflow = 0.0;
        if ( iGearChanged ) // Update speed overflow when gear changes occur
            pCar->fSpeedOverflow = pCar->fFinalSpeed - pCar->fBaseSpeed;
        if ( ( char )pCar->byGearAyMax != -1 ) // Update car pitch dynamics based on acceleration
        {
            if ( iCarDesignIdx == 9 )
            { // Special pitch handling for cheat mode (car design 9)
                if ( cheat_control && pCar->fRPMRatio < 1.0 )
                {
                    iPitchDelta = 32 * pEngineData->iPitchAccelRate + pCar->iPitchDynamicOffset;
                    pCar->iPitchDynamicOffset = iPitchDelta;
                    iMaxPitchOffset_1 = pEngineData->iMaxPitchOffset;
                    if ( 12 * iMaxPitchOffset_1 < iPitchDelta )
                        pCar->iPitchDynamicOffset = 12 * iMaxPitchOffset_1;
                }
                else
                {
                    iPitchDynamicOffset = pCar->iPitchDynamicOffset;
                    iMaxPitchOffset = pEngineData->iMaxPitchOffset;
                    if ( iPitchDynamicOffset > iMaxPitchOffset )
                    {
                        fPitchDecayAmount = ( float )( iPitchDynamicOffset - iMaxPitchOffset );
                        if ( ( double )( 48 * pEngineData->iPitchAccelRate ) <
                             fPitchDecayAmount ) // Handle extreme pitch: reset camera offsets and apply damage
                        {
                            pCar->iCameraOscillationPhase = 0;
                            pCar->iRollDampingMomentum = 0;
                            pCar->iRollCameraOffset = 0;
                            iOldPitchOffset = pCar->iPitchDynamicOffset;
                            pCar->iPitchDynamicOffset = 0;
                            pCar->iPitchCameraOffset = iOldPitchOffset;
                            fPitchDecayAmount = 0.0;
                            pCar->iPitchBackup = iOldPitchOffset;
                        }
                        dPitchDecay = ( double )pCar->iPitchDynamicOffset - fPitchDecayAmount;
                        //_CHP();
                        pCar->iPitchDynamicOffset = ( int )dPitchDecay;
                    }
                    else
                    {
                        pCar->iPitchDynamicOffset += pEngineData->iPitchAccelRate;
                    }
                }
            }
            else
            {
                iPitchDeltaNormal =
                    pEngineData->iPitchAccelRate +
                    pCar->iPitchDynamicOffset; // Normal cars: increase pitch with acceleration, clamp to max
                pCar->iPitchDynamicOffset = iPitchDeltaNormal;
                iMaxPitchNormal = pEngineData->iMaxPitchOffset;
                if ( iPitchDeltaNormal > iMaxPitchNormal )
                    pCar->iPitchDynamicOffset = iMaxPitchNormal;
            }
        }
    }
}

// Compute speed while coasting.
void FreeWheel( tCar *pCar )
{
    int iCarDesignIdx;
    int iGearAyMax;
    tCarEngine *pEngineData;
    int iCurrChunk;
    double dInitialDecelerationCalc;
    int iNextChunk;
    tData *pTrackData;
    tTrackInfo *pTrackInfo; // ebp
    double dGravityFactor;
    double dCalculatedPower;
    double dRPMRatioChange;
    int iPitchDynamicOffset;
    int iPitchDeltaNeg;
    int iNoseUpRecoveryRate;
    float fAdjustedDecelerationRate;
    float fDecelerationRate;
    float fTrackHalfWidth;
    float fAdjustedGravity;
    int iNextChunkIdx;
    float fCurrentPower;
    float fRPMRatioChange;
    float *pSpds;
    float fGravityMultiplier;
    float fHealthFactor;
    float fRPMRatio;
    float fBaseSpeed;
    float fNewBaseSpeed;

    pCar->byAccelerating = 0; // Initialize freewheeling state and engine status
    pCar->iEngineState = 8;
    fHealthFactor =
        ( pCar->fHealth + 34.0f ) * 0.01f; // Calculate health factor (0-1) based on car damage, capped at 1.0
    iCarDesignIdx = pCar->byCarDesignIdx;
    iGearAyMax = ( char )pCar->byGearAyMax;
    fBaseSpeed = pCar->fBaseSpeed;
    pEngineData = &CarEngines.engines[iCarDesignIdx];
    if ( fHealthFactor > 1.0 )
        fHealthFactor = 1.0;
    pSpds = pEngineData->pSpds;
    if ( iGearAyMax < 0 ) // Handle reverse gear: calculate base speed using RPM ratio
        fBaseSpeed = pCar->fRPMRatio * *pEngineData->pSpds * fHealthFactor;
    iCurrChunk = pCar->nCurrChunk;
    fDecelerationRate = pSpds[pEngineData->iNumGears - 1] /
                        ( pEngineData->fDragCoefficient *
                          256.0f ); // Calculate base deceleration rate from top gear max speed and drag coefficient
    if ( iCurrChunk == -1 )         // Off-track: apply 16x deceleration penalty
    {
        dInitialDecelerationCalc = fBaseSpeed - fDecelerationRate * 16.0;
    }
    else
    {
        iNextChunk = iCurrChunk + 1; // On-track: calculate track physics effects (banking, gravity)
        iNextChunkIdx = iNextChunk;
        if ( iNextChunk == TRAK_LEN )
            iNextChunkIdx = TRAK_LEN ^ iNextChunk;
        pTrackData = &localdata[pCar->nCurrChunk];
        fTrackHalfWidth =
            ( ( pCar->pos.fX + pTrackData->fTrackHalfLength ) * localdata[iNextChunkIdx].fTrackHalfWidth -
              ( pCar->pos.fX - pTrackData->fTrackHalfLength ) * localdata[pCar->nCurrChunk].fTrackHalfWidth ) /
            ( pTrackData->fTrackHalfLength * 2.0f ); // Calculate interpolated track half-width at car position
        pTrackInfo = &TrackInfo[pCar->nCurrChunk];
        if ( pCar->pos.fY <=
             ( double )fTrackHalfWidth ) // Select banking angle based on car position (left/right/center of track)
        {
            if ( -fTrackHalfWidth <= pCar->pos.fY )
                fAdjustedGravity = pTrackData->gravity.fY; // fY = adjusted gravity Y component based on track banking
            else
                fAdjustedGravity = pTrackData->gravity.fY * tcos[pTrackInfo->iRightBankAngle & 0x3FFF] -
                                   pTrackData->gravity.fZ * tsin[pTrackInfo->iRightBankAngle & 0x3FFF];
        }
        else
        {
            fAdjustedGravity = pTrackData->gravity.fY * tcos[pTrackInfo->iLeftBankAngle & 0x3FFF] +
                               pTrackData->gravity.fZ * tsin[pTrackInfo->iLeftBankAngle & 0x3FFF];
        }
        dGravityFactor =
            ( pTrackData->gravity.fX * tcos[pCar->nYaw] + fAdjustedGravity * tsin[pCar->nYaw] ) * -0.3333333333333333f +
            1.0f; // Calculate gravity factor based on track inclination and car orientation
        fGravityMultiplier = ( float )dGravityFactor;
        if ( dGravityFactor < 0.5 )
            fGravityMultiplier = 0.5f;
        fAdjustedDecelerationRate = fDecelerationRate * fGravityMultiplier;
        if ( iGearAyMax == -1 ) // Apply different deceleration rates: 6x for neutral gear, 1x for forward gears
            dInitialDecelerationCalc = fBaseSpeed - fAdjustedDecelerationRate * 6.0;
        else
            dInitialDecelerationCalc = fBaseSpeed - fAdjustedDecelerationRate;
    }
    fNewBaseSpeed = ( float )dInitialDecelerationCalc;
    if ( fNewBaseSpeed < 0.0 )
        fNewBaseSpeed = 0.0;
    if ( iGearAyMax >= 0 ) // Calculate RPM ratio and power for current gear
    {
        fRPMRatio = fNewBaseSpeed / ( pSpds[iGearAyMax] * fHealthFactor );
        if ( fRPMRatio > 1.0 )
            fRPMRatio = 1.0f;
        dCalculatedPower = ( float )calc_pow( iCarDesignIdx, iGearAyMax, fRPMRatio );
    }
    else
    {
        fRPMRatio = fNewBaseSpeed / ( *pSpds * fHealthFactor );
        if ( fRPMRatio > 1.0 )
            fRPMRatio = 1.0f;
        dCalculatedPower = ( float )calc_pow( iCarDesignIdx, 0, fRPMRatio );
    }
    fCurrentPower = ( float )dCalculatedPower;
    if ( iGearAyMax > 0 && human_control[pCar->iDriverIdx] != 2 &&
         ( double )pEngineData->pChgs[2 * iGearAyMax - 1] >
             fCurrentPower ) // Auto downshift: check if power is below gear change threshold
    {
        fRPMRatio = fNewBaseSpeed / ( pSpds[--iGearAyMax] * fHealthFactor );
        if ( fRPMRatio > 1.0 )
            fRPMRatio = 1.0f;
        fCurrentPower = ( float )calc_pow( iCarDesignIdx, iGearAyMax, fRPMRatio );
    }
    dRPMRatioChange = fRPMRatio - pCar->fRPMRatio;
    pCar->byGearAyMax = iGearAyMax;
    pCar->fPower = fCurrentPower;
    fRPMRatioChange = ( float )dRPMRatioChange;
    if ( pCar->nCurrChunk != -1 && iGearAyMax != -1 ) // Limit RPM ratio changes to realistic values when on track
    {
        if ( fRPMRatioChange <= 0.03 )
        {
            if ( fRPMRatioChange < -0.1 )
                fRPMRatioChange = -0.1f;
        }
        else
        {
            fRPMRatioChange = 0.029999999f;
        }
    }
    pCar->fRPMRatio = pCar->fRPMRatio + fRPMRatioChange;
    if ( iGearAyMax == -1 ) // Handle special cases: neutral gear (0) and reverse gear (negate speed)
    {
        fNewBaseSpeed = 0.0;
    }
    else if ( iGearAyMax == -2 )
    {
        fNewBaseSpeed = -fNewBaseSpeed;
        //HIBYTE(fNewBaseSpeed) ^= 0x80u;
    }
    iPitchDynamicOffset = pCar->iPitchDynamicOffset; // Update car pitch dynamics: gradual recovery to neutral position
    pCar->fBaseSpeed = fNewBaseSpeed;
    if ( iPitchDynamicOffset >= 0 )
    {
        iNoseUpRecoveryRate = pEngineData->iNoseUpRecoveryRate;
        pCar->iPitchDynamicOffset = iPitchDynamicOffset - iNoseUpRecoveryRate;
        if ( iPitchDynamicOffset - iNoseUpRecoveryRate >= 0 )
            return;
    }
    else
    {
        iPitchDeltaNeg = iPitchDynamicOffset + pEngineData->iNoseDownRecoveryRate;
        pCar->iPitchDynamicOffset = iPitchDeltaNeg;
        if ( iPitchDeltaNeg <= 0 )
            return;
    }
    pCar->iPitchDynamicOffset = 0;
}

// Apply braking to the current drivetrain.
void Decelerate( tCar *pCar )
{
    int iCarDesignIdx;
    tCarEngine *pEngineData;
    int byGearAyMax;
    int iCurrChunk;
    double dInitialDecelerationCalc;
    int iNextChunk;
    tData *pTrackData;
    tTrackInfo *pTrackInfo; // ebp
    double dGravityFactor;
    double dCalculatedPower;
    double dRPMRatioChange;
    int iPitchDelta; // ebp
    int iMinPitchOffset;
    int iPitchDeltaNeg;
    int iPitchDeltaPos;
    float fTrackHalfWidth;
    float fAdjustedGravity;
    int iNextChunkIdx;
    float fRPMRatioChange;
    float fDecelerationRate;
    float fCurrentPower;
    float *pSpds;
    float fGravityMultiplier;
    float fHealthFactor;
    float fRPMRatio;
    float fBaseSpeed;
    float fNewBaseSpeed;
    float fNewSpeedOverflow;

    pCar->byAccelerating = 0; // Initialize car status flags for deceleration
    pCar->iEngineState = 6;
    fHealthFactor =
        ( pCar->fHealth + 34.0f ) * 0.01f; // Calculate health factor (0-1) based on car damage, capped at 1.0
    iCarDesignIdx = pCar->byCarDesignIdx;
    pEngineData = &CarEngines.engines[iCarDesignIdx];
    fBaseSpeed = pCar->fBaseSpeed;
    if ( fHealthFactor > 1.0 )
        fHealthFactor = 1.0;
    byGearAyMax = ( char )pCar->byGearAyMax;
    pSpds = pEngineData->pSpds;
    if ( byGearAyMax < 0 ) // Handle reverse gear: calculate base speed using RPM ratio
        fBaseSpeed = pCar->fRPMRatio * *pEngineData->pSpds * fHealthFactor;
    iCurrChunk = pCar->nCurrChunk;
    fDecelerationRate =
        pSpds[pEngineData->iNumGears - 1] /
        ( pEngineData->fDragCoefficient * 36.0f ); // Calculate base deceleration rate from top gear max speed
    if ( iCurrChunk == -1 )                        // Off-track: apply 3x deceleration penalty
    {
        dInitialDecelerationCalc = fBaseSpeed - fDecelerationRate * 3.0f;
    }
    else if ( human_control[pCar->iDriverIdx] ) // Human players: apply track banking and gravity effects
    {
        iNextChunk = iCurrChunk + 1;
        iNextChunkIdx = iNextChunk;
        if ( iNextChunk == TRAK_LEN )
            iNextChunkIdx = TRAK_LEN ^ iNextChunk;
        pTrackData = &localdata[pCar->nCurrChunk];
        fTrackHalfWidth =
            ( ( pCar->pos.fX + pTrackData->fTrackHalfLength ) * localdata[iNextChunkIdx].fTrackHalfWidth -
              ( pCar->pos.fX - pTrackData->fTrackHalfLength ) * localdata[pCar->nCurrChunk].fTrackHalfWidth ) /
            ( pTrackData->fTrackHalfLength * 2.0f ); // Calculate interpolated track half-width at car position
        pTrackInfo = &TrackInfo[pCar->nCurrChunk];
        if ( pCar->pos.fY <=
             ( double )fTrackHalfWidth ) // Select banking angle based on car position (left/right/center of track)
        {
            if ( -fTrackHalfWidth <= pCar->pos.fY )
                fAdjustedGravity = pTrackData->gravity.fY;
            else
                fAdjustedGravity = pTrackData->gravity.fY * tcos[pTrackInfo->iRightBankAngle & 0x3FFF] -
                                   pTrackData->gravity.fZ * tsin[pTrackInfo->iRightBankAngle & 0x3FFF];
        }
        else
        {
            fAdjustedGravity = pTrackData->gravity.fY * tcos[pTrackInfo->iLeftBankAngle & 0x3FFF] +
                               pTrackData->gravity.fZ * tsin[pTrackInfo->iLeftBankAngle & 0x3FFF];
        }
        dGravityFactor =
            ( pTrackData->gravity.fX * tcos[pCar->nYaw] + fAdjustedGravity * tsin[pCar->nYaw] ) * -0.3333333333333333 +
            1.0; // Calculate gravity factor based on track inclination and car orientation
        fGravityMultiplier = ( float )dGravityFactor;
        if ( dGravityFactor < 0.5 )
            fGravityMultiplier = 0.5f;
        dInitialDecelerationCalc = fBaseSpeed - fDecelerationRate * fGravityMultiplier;
    }
    else
    {
        dInitialDecelerationCalc = fBaseSpeed - fDecelerationRate; // AI players: apply standard deceleration rate
    }
    fNewBaseSpeed = ( float )dInitialDecelerationCalc;
    if ( fNewBaseSpeed < 0.0 )
        fNewBaseSpeed = 0.0;
    if ( byGearAyMax >= 0 ) // Calculate RPM ratio and power for current gear
    {
        fRPMRatio = fNewBaseSpeed / ( pSpds[byGearAyMax] * fHealthFactor );
        if ( fRPMRatio > 1.0 )
            fRPMRatio = 1.0f;
        dCalculatedPower = calc_pow( iCarDesignIdx, byGearAyMax, fRPMRatio );
    }
    else
    {
        fRPMRatio = fNewBaseSpeed / ( *pSpds * fHealthFactor );
        if ( fRPMRatio > 1.0 )
            fRPMRatio = 1.0f;
        dCalculatedPower = calc_pow( iCarDesignIdx, 0, fRPMRatio );
    }
    fCurrentPower = ( float )dCalculatedPower;
    if ( byGearAyMax > 0 && human_control[pCar->iDriverIdx] != 2 &&
         ( double )pEngineData->pChgs[2 * byGearAyMax - 1] >
             fCurrentPower ) // Auto downshift: check if power is below gear change threshold
    {
        fRPMRatio = fNewBaseSpeed / ( pSpds[--byGearAyMax] * fHealthFactor );
        if ( fRPMRatio > 1.0 )
            fRPMRatio = 1.0f;
        fCurrentPower = ( float )calc_pow( iCarDesignIdx, byGearAyMax, fRPMRatio );
    }
    dRPMRatioChange = fRPMRatio - pCar->fRPMRatio;
    pCar->byGearAyMax = byGearAyMax;
    pCar->fPower = fCurrentPower;
    fRPMRatioChange = ( float )dRPMRatioChange;
    if ( pCar->nCurrChunk != -1 && byGearAyMax != -1 )
    { // Limit RPM ratio changes to realistic values when on track
        if ( fRPMRatioChange <= 0.03 )
        {
            if ( fRPMRatioChange < -0.1 )
                fRPMRatioChange = -0.1f;
        }
        else
        {
            fRPMRatioChange = 0.029999999f;
        }
    }
    pCar->fRPMRatio = pCar->fRPMRatio + fRPMRatioChange;
    if ( byGearAyMax == -1 ) // Handle special cases: neutral gear (0) and reverse gear (negate speed)
    {
        fNewBaseSpeed = 0.0;
    }
    else if ( byGearAyMax == -2 )
    {
        fNewBaseSpeed = -fNewBaseSpeed;
        //HIBYTE(fNewBaseSpeed) ^= 0x80u;
    }
    pCar->fBaseSpeed = fNewBaseSpeed;
    fNewSpeedOverflow =
        pCar->fSpeedOverflow - fDecelerationRate; // Update speed overflow, reducing it by deceleration rate
    if ( fNewSpeedOverflow < 0.0 )
        fNewSpeedOverflow = 0.0;
    pCar->fSpeedOverflow = fNewSpeedOverflow;
    if ( byGearAyMax < 0 )
        pCar->fSpeedOverflow = 0.0;
    if ( pCar->fFinalSpeed <= 0.0 ) // Update car pitch dynamics based on movement direction
    {
        if ( pCar->iPitchDynamicOffset >= 0 )
        {
            iPitchDeltaPos = pCar->iPitchDynamicOffset - pEngineData->iNoseUpRecoveryRate;
            pCar->iPitchDynamicOffset = iPitchDeltaPos;
            if ( iPitchDeltaPos >= 0 )
                return;
        }
        else
        {
            iPitchDeltaNeg = pEngineData->iNoseDownRecoveryRate + pCar->iPitchDynamicOffset;
            pCar->iPitchDynamicOffset = iPitchDeltaNeg;
            if ( iPitchDeltaNeg <= 0 )
                return;
        }
        pCar->iPitchDynamicOffset = 0;
    }
    else
    {
        iPitchDelta = pCar->iPitchDynamicOffset - pEngineData->iPitchDecayRate;
        pCar->iPitchDynamicOffset = iPitchDelta;
        iMinPitchOffset = pEngineData->iMinPitchOffset;
        if ( iPitchDelta < iMinPitchOffset )
            pCar->iPitchDynamicOffset = iMinPitchOffset;
    }
}

// Resolve a collision on the left side of the car.
void hitleft( tCar *pCar, int iSampleIdx, int iIsRightSide )
{ // Calculate maximum yaw change based on speed (capped at 500.0)
    double dSpeedScale;
    int iYaw3;
    int iCollisionAngle;
    double dDamageAmount;
    double dVelX;
    double dVelY;
    int iAngleIdx;
    int iNewYaw;
    //int16 nFpuTemp1; // fps
    double dAngleCalc;
    double dFinalSpeed;
    int iReverseYaw;
    //int16 nFpuTemp2; // fps
    double dReverseAngle;
    int iYawDiff;
    int iConstrainedYaw;
    int16 nNewYawValue; // ax
    float fDamageFloat;
    float fFinalSpeed;
    float fNegVelX;
    float fNegVelY;
    int iMaxYawChange;
    float fVelX;
    float fTangentialVel;
    float fVelY;
    float fFinalVelX;
    float fFinalVelY;
    float fPerpVel;
    float fNegPerpVel;

    if ( pCar->fFinalSpeed >= 500.0 )
    {
        iMaxYawChange = 512;
    }
    else
    {
        dSpeedScale = pCar->fFinalSpeed * 512.0 * 0.0020000001;
        //_CHP();
        iMaxYawChange = ( int )dSpeedScale;
    }
    iYaw3 = pCar->nActualYaw;
    fVelX = tcos[iYaw3] * pCar->fFinalSpeed; // Calculate velocity components from car's current speed and direction
    fVelY = tsin[iYaw3] * pCar->fFinalSpeed;
    if ( iIsRightSide ) // Select collision angle based on left/right side (a3 parameter)
        iCollisionAngle = rightang;
    else
        iCollisionAngle = leftang;
    fTangentialVel = fVelX * tcos[iCollisionAngle] +
                     fVelY * tsin[iCollisionAngle]; // Transform velocity vector to collision surface coordinate system
    fPerpVel = -fVelX * tsin[iCollisionAngle] + fVelY * tcos[iCollisionAngle];
    if ( !pCar->byCollisionTimer ) // Check if car is not already in collision state (byUnk63 flag)
    {                              // If velocity into wall is positive, play collision sound and calculate damage
        if ( fPerpVel > 0.0 )
        {
            //_CHP();

            if ( death_race )
                dDamageAmount = fVelY * 0.006 * 4.0;
            else
                dDamageAmount = fVelY * 0.006;
            fDamageFloat = ( float )dDamageAmount;
            dodamage( pCar, fDamageFloat );
        }
        fPerpVel = fPerpVel * -0.6f; // Apply collision physics - reverse perpendicular velocity with damping
        fTangentialVel = fTangentialVel * 0.8f;
    }
    //_CHP();
    fNegPerpVel = ( float )-abs( ( int )fPerpVel );
    dVelX = fTangentialVel; // Transform velocity back to world coordinates after collision response
    dVelY = fTangentialVel;
    if ( iIsRightSide )
        iAngleIdx = rightang;
    else
        iAngleIdx = leftang;
    fFinalVelX = ( float )dVelY * tcos[iAngleIdx] - fNegPerpVel * tsin[iAngleIdx];
    fFinalVelY = ( float )dVelX * tsin[iAngleIdx] + fNegPerpVel * tcos[iAngleIdx];
    if ( pCar->fHealth <= 0.0 &&
         fFinalVelY == -40.0 ) // Special case - if car is dead and velocity is exactly -40, stop completely
    {
        pCar->fFinalSpeed = 0.0;
    }
    else
    { // Handle reverse motion - calculate new direction and speed
        if ( pCar->fFinalSpeed < 0.0 )
        {
            fNegVelX = -fFinalVelX;
            if ( fabs( fNegVelX ) > FLT_EPSILON || fabs( -fFinalVelY ) )
            {
                //if ((LODWORD(fNegVelX) & 0x7FFFFFFF) != 0 || fabs(-fFinalVelY)) {
                fNegVelY = -fFinalVelY;
                dReverseAngle = atan2( fNegVelY, fNegVelX ) * 16384.0 / 6.28318530718;
                //dReverseAngle = IF_DATAN2(nFpuTemp2, fNegVelY, fNegVelX) * 16384.0 / 6.28318530718;
                //_CHP();
                iReverseYaw = ( int )dReverseAngle & 0x3FFF;
            }
            else
            {
                iReverseYaw = 0;
            }
            pCar->nActualYaw = iReverseYaw;
            dFinalSpeed = -sqrt( fFinalVelX * fFinalVelX + fFinalVelY * fFinalVelY );
        }
        else
        { // Handle forward motion - calculate new direction and speed
            if ( fabs( dVelY * tcos[iAngleIdx] - fNegPerpVel * tsin[iAngleIdx] ) ||
                 fabs( dVelX * tsin[iAngleIdx] + fNegPerpVel * tcos[iAngleIdx] ) )
            {
                dAngleCalc = atan2( fFinalVelY, fFinalVelX ) * 16384.0 / 6.28318530718;
                //dAngleCalc = IF_DATAN2(nFpuTemp1, fFinalVelY, fFinalVelX) * 16384.0 / 6.28318530718;
                //_CHP();
                iNewYaw = ( int )dAngleCalc & 0x3FFF;
            }
            else
            {
                iNewYaw = 0;
            }
            pCar->nActualYaw = iNewYaw;
            dFinalSpeed = sqrt( fFinalVelX * fFinalVelX + fFinalVelY * fFinalVelY );
        }
        pCar->fFinalSpeed = ( float )dFinalSpeed;
    }
    iYawDiff = pCar->nActualYaw - pCar->nYaw; // Apply yaw constraints - limit how fast car can turn based on speed
    iConstrainedYaw = iYawDiff + ( iYawDiff < 0 ? 0x4000 : 0 );
    if ( iConstrainedYaw > 0x2000 )
        iConstrainedYaw -= 0x4000;
    if ( iConstrainedYaw > iMaxYawChange )
        iConstrainedYaw = iMaxYawChange;
    if ( iConstrainedYaw < -iMaxYawChange )
        iConstrainedYaw = -iMaxYawChange;
    fFinalSpeed = pCar->fFinalSpeed;
    nNewYawValue = pCar->nYaw + iConstrainedYaw;
    nNewYawValue &= 0x3FFF;
    //HIBYTE(nNewYawValue) &= 0x3Fu;
    pCar->nYaw = nNewYawValue;
    SetEngine( pCar,
               fFinalSpeed ); // Apply final changes - update engine, reset steering, flatten car, set collision timer
    pCar->iSteeringInput = 0;

    pCar->byCollisionTimer = 18;
}

// Resolve a collision on the right side of the car.
void hitright( tCar *pCar, int iSampleIdx, int iIsRightSide )
{ // Calculate maximum yaw change based on speed (capped at 500.0)
    double dSpeedScale;
    int iYaw3;
    int iCollisionAngle;
    double dAbsVelY;
    double dDamageAmount;
    double dVelX;
    double dVelY;
    int iAngleIdx;
    int iNewYaw;
    //int16 nFpuTemp1; // fps
    double dAngleCalc;
    double dFinalSpeed;
    int iReverseYaw;
    //int16 nFpuTemp2; // fps
    double dReverseAngle;
    int iYawDiff;
    int iConstrainedYaw;
    int16 nNewYawValue; // ax
    float fDamageFloat;
    float fNegVelX;
    float fNegVelY;
    float fAbsVelYFloat;
    int iMaxYawChange;
    float fVelX;
    float fVelY;
    float fTangentialVel;
    float fFinalVelX;
    float fPerpVel;
    float fAbsPerpVel;
    float fFinalVelY;

    if ( pCar->fFinalSpeed >= 500.0 )
    {
        iMaxYawChange = 512;
    }
    else
    {
        dSpeedScale = pCar->fFinalSpeed * 512.0 * 0.0020000001;
        //_CHP();
        iMaxYawChange = ( int )dSpeedScale;
    }
    iYaw3 = pCar->nActualYaw;
    fVelX = tcos[iYaw3] * pCar->fFinalSpeed; // Calculate velocity components from car's current speed and direction
    fVelY = tsin[iYaw3] * pCar->fFinalSpeed;
    if ( iIsRightSide ) // Select collision angle based on left/right side (iIsRightSide parameter)
        iCollisionAngle = rightang;
    else
        iCollisionAngle = leftang;
    fTangentialVel = fVelX * tcos[iCollisionAngle] +
                     fVelY * tsin[iCollisionAngle]; // Transform velocity vector to collision surface coordinate system
    fPerpVel = -fVelX * tsin[iCollisionAngle] + fVelY * tcos[iCollisionAngle];
    if ( !pCar->byCollisionTimer ) // Check if car is not already in collision state (byCollisionTimer)
    {                              // If velocity into wall is negative, play collision sound and calculate damage
        if ( fVelY < 0.0 )
        {
            dAbsVelY = -fVelY;
            fAbsVelYFloat = ( float )dAbsVelY;
            //_CHP();

            if ( death_race )
                dDamageAmount = fAbsVelYFloat * 0.006 * 4.0;
            else
                dDamageAmount = fAbsVelYFloat * 0.006;
            fDamageFloat = ( float )dDamageAmount;
            dodamage( pCar, fDamageFloat );
        }
        fPerpVel = fPerpVel * -0.6f; // Apply collision physics - reverse perpendicular velocity with damping
        fTangentialVel = fTangentialVel * 0.8f;
    }
    //_CHP();
    fAbsPerpVel = ( float )( int )abs( ( int )fPerpVel );
    dVelX = fTangentialVel; // Transform velocity back to world coordinates after collision response
    dVelY = fTangentialVel;
    if ( iIsRightSide )
        iAngleIdx = rightang;
    else
        iAngleIdx = leftang;
    fFinalVelX = ( float )dVelY * tcos[iAngleIdx] - fAbsPerpVel * tsin[iAngleIdx];
    fFinalVelY = ( float )dVelX * tsin[iAngleIdx] + fAbsPerpVel * tcos[iAngleIdx];
    if ( pCar->fHealth <= 0.0 &&
         fFinalVelY == 40.0 ) // Special case - if car is dead and velocity is exactly 40, stop completely
    {
        pCar->fFinalSpeed = 0.0;
    }
    else
    { // Handle reverse motion - calculate new direction and speed
        if ( pCar->fFinalSpeed < 0.0 )
        {
            fNegVelX = -fFinalVelX;
            if ( fabs( fNegVelX ) > FLT_EPSILON || fabs( -fFinalVelY ) )
            {
                //if ((LODWORD(fNegVelX) & 0x7FFFFFFF) != 0 || fabs(-fFinalVelY)) {
                fNegVelY = -fFinalVelY;
                dReverseAngle = atan2( fNegVelY, fNegVelX ) * 16384.0 / 6.28318530718;
                //_CHP();
                iReverseYaw = ( int )dReverseAngle & 0x3FFF;
            }
            else
            {
                iReverseYaw = 0;
            }
            pCar->nActualYaw = iReverseYaw;
            dFinalSpeed = -sqrt( fFinalVelX * fFinalVelX + fFinalVelY * fFinalVelY );
        }
        else
        { // Handle forward motion - calculate new direction and speed
            if ( fabs( dVelY * tcos[iAngleIdx] - fAbsPerpVel * tsin[iAngleIdx] ) ||
                 fabs( dVelX * tsin[iAngleIdx] + fAbsPerpVel * tcos[iAngleIdx] ) )
            {
                dAngleCalc = atan2( fFinalVelY, fFinalVelX ) * 16384.0 / 6.28318530718;
                //_CHP();
                iNewYaw = ( int )dAngleCalc & 0x3FFF;
            }
            else
            {
                iNewYaw = 0;
            }
            pCar->nActualYaw = iNewYaw;
            dFinalSpeed = sqrt( fFinalVelX * fFinalVelX + fFinalVelY * fFinalVelY );
        }
        pCar->fFinalSpeed = ( float )dFinalSpeed;
    }
    if ( !pCar->byCollisionTimer )
    {
        iYawDiff = pCar->nActualYaw - pCar->nYaw; // Apply yaw constraints only if not in collision state
        iConstrainedYaw = iYawDiff + ( iYawDiff < 0 ? 0x4000 : 0 );
        if ( iConstrainedYaw > 0x2000 )
            iConstrainedYaw -= 0x4000;
        if ( iConstrainedYaw > iMaxYawChange )
            iConstrainedYaw = iMaxYawChange;
        if ( iConstrainedYaw < -iMaxYawChange )
            iConstrainedYaw = -iMaxYawChange;
        nNewYawValue = pCar->nYaw + iConstrainedYaw;
        nNewYawValue &= 0x3FFFu;
        //HIBYTE(nNewYawValue) &= 0x3Fu;
        pCar->nYaw = nNewYawValue;
    }
    SetEngine(
        pCar,
        pCar->fFinalSpeed ); // Apply final changes - update engine, reset steering, flatten car, set collision timer
    pCar->iSteeringInput = 0;

    pCar->byCollisionTimer = 18;
}

// Prepare the gear curves and speed tables for each design.
void InitCarStructs( )
{
    int carDesignIndex;
    int v1;
    int carDesignIndex2;
    int iNumGears;
    float *pSpds;
    int j;
    double v6;
    int iCurrGear;
    int iChgIdx;
    int carDesignIndex3;
    int iRevsOffset; // ebp
    int iNextGear;
    float fChg;
    float fNextChg;
    int16 i;

    for ( i = 0; i < 14; ++i )
    {
        carDesignIndex = ( int )i;
        v1 = 0;
        carDesignIndex2 = CAR_DESIGN_AUTO;
        iNumGears = CarEngines.engines[carDesignIndex].iNumGears;
        pSpds = CarEngines.engines[carDesignIndex].pSpds;
        while ( v1 < i )
        {
            if ( pSpds == CarEngines.engines[carDesignIndex2].pSpds )
                iNumGears = -1;
            carDesignIndex2 = ( ( int )carDesignIndex2 + 1 );
            ++v1;
        }
        for ( j = 0; j < iNumGears; *( pSpds - 1 ) = ( float )v6 )
        {
            v6 = *pSpds++ * 2.2;
            ++j;
        }
        iCurrGear = 0;
        // Shift tables contain one pair per transition between adjacent gears.
        if ( iNumGears > 1 )
        {
            iChgIdx = 0;
            do
            {
                carDesignIndex3 = ( int )i; // why is this defined a second time
                iRevsOffset = 12 * i;
                fChg = ( float )CarEngines.engines[carDesignIndex3].pChgs[iChgIdx];
                eng_chg_revs[iChgIdx + iRevsOffset] =
                    ( float )calc_revs( CarEngines.engines[carDesignIndex3].pRevs, iCurrGear, fChg );
                fNextChg = ( float )CarEngines.engines[carDesignIndex3].pChgs[iChgIdx + 1];
                iChgIdx += 2;
                iNextGear = iCurrGear++;
                eng_chg_revs[iChgIdx + iRevsOffset - 1] =
                    ( float )calc_revs( CarEngines.engines[carDesignIndex3].pRevs, iNextGear, fNextChg );
            } while ( iCurrGear < iNumGears - 1 );
        }
    }
    for ( int iCarIdx = 0; iCarIdx < 14; iCarIdx++ )
    {
        for ( int i = 0; i < CarEngines.engines[iCarIdx].iNumGears; i++ )
        {
            StoreEngines[iCarIdx].speeds[i] = CarEngines.engines[iCarIdx].pSpds[i];
        }
    }
}
