
// Scan nearby sections for cars converging on either side.
void findnearcarsforce( tCar *pCar, int *piLeftCarIdx, float *pfLeftTime, int *piRightCarIdx, float *pfRightTime,
                        float *pfTargetX, float *pfTargetY )
{
    int iTrakLen;
    double dAbsSpeed;
    int nCurrChunk;
    tData *pTrackData;
    double dTrackPos;
    double dNewTrackPos;
    int iNextChunk;
    double dYPos;
    double dTempX;
    double dTempY;
    double dTempZ;
    tData *pCurrTrackData;
    int iCarIdx;
    int iDriverIdx;
    int iChunkDiff;
    double dOtherCarSpeed;
    int iTrakLenTemp;
    int iChunkIdx;
    int iCounter;
    double dDistanceCalc;
    int iOtherCarChunk;
    double dTempDistance;
    signed int i;
    int iSideFlag;
    double dSpeedDiff;
    float *pOutParam;
    float fOutValue;
    float fSpeedForCalc;
    float fStrategyValue;
    float fTrackPos;
    float fOwnSpeedForward;
    int iLeftCarIdx;
    int iRightCarIdx;
    float fCarWidth;
    float fTrackLength;
    float fSpeedDiffCalc;
    float fOtherCarSpeed;
    float fForwardPos;
    float fReversePos;
    float fLeftTime;
    float fRightTime;
    int iCarLoopIdx;
    float fTimeToCollision;
    int iNormalizedChunkDiff;
    float fDistFromChunk;
    float fDistance;
    float fNegDistance;
    float fAdjustedDistance;

    iTrakLen = TRAK_LEN;
    fStrategyValue = CarStrategy[pCar->iDriverIdx].fAvoidDistance; // Get AI strategy value for car avoidance distance
    dAbsSpeed = fabs( pCar->fFinalSpeed );                         // Calculate absolute speed for distance scaling
    if ( dAbsSpeed < 450.0 )
    {
        fSpeedForCalc = ( float )dAbsSpeed;
        fStrategyValue = ( fStrategyValue + -1000.0f ) * fSpeedForCalc * 0.0022222223f + 1000.0f;
    }
    fLeftTime = -10000.0;
    fRightTime = -10000.0;
    nCurrChunk = pCar->nCurrChunk;
    iLeftCarIdx = -1;
    iRightCarIdx = -1;
    if ( pCar->iBobMode ) // Calculate look-ahead position based on revenge mode
    {
        fReversePos = pCar->pos.fX - localdata[nCurrChunk].fTrackHalfLength - fStrategyValue;
        while ( -2.0 * localdata[nCurrChunk].fTrackHalfLength > fReversePos )
        {
            dNewTrackPos = 2.0 * localdata[nCurrChunk--].fTrackHalfLength + fReversePos;
            fReversePos = ( float )dNewTrackPos;
            if ( nCurrChunk < 0 )
                nCurrChunk = TRAK_LEN - 1;
        }
        pTrackData = &localdata[nCurrChunk];
        dTrackPos = fReversePos + pTrackData->fTrackHalfLength;
    }
    else
    {
        fForwardPos = fStrategyValue + pCar->pos.fX + localdata[nCurrChunk].fTrackHalfLength;
        while ( 1 )
        {
            fTrackLength = 2.0f * localdata[nCurrChunk].fTrackHalfLength;
            if ( fForwardPos <= ( double )fTrackLength )
                break;
            ++nCurrChunk;
            fForwardPos = fForwardPos - fTrackLength;
            if ( nCurrChunk == TRAK_LEN )
                nCurrChunk ^= TRAK_LEN;
        }
        pTrackData = &localdata[nCurrChunk];
        dTrackPos = fForwardPos - pTrackData->fTrackHalfLength;
    }
    fTrackPos = ( float )dTrackPos;
    iNextChunk = nCurrChunk + 1;
    if ( iNextChunk == TRAK_LEN )
        iNextChunk ^= TRAK_LEN;
    dYPos =
        ( ( pTrackData->fTrackHalfLength - fTrackPos ) * *( &pTrackData->fAILine1 + pCar->iAICurrentLine ) +
          ( fTrackPos + pTrackData->fTrackHalfLength ) * *( &localdata[iNextChunk].fAILine1 + pCar->iAICurrentLine ) ) /
        ( pTrackData->fTrackHalfLength * 2.0 );
    dTempX = pTrackData->pointAy[1].fX * fTrackPos + pTrackData->pointAy[1].fY * dYPos - pTrackData->pointAy[3].fY;
    dTempY = pTrackData->pointAy[0].fY * dYPos + pTrackData->pointAy[0].fX * fTrackPos - pTrackData->pointAy[3].fX;
    dTempZ = fTrackPos * pTrackData->pointAy[2].fX + dYPos * pTrackData->pointAy[2].fY - pTrackData->pointAy[3].fZ;
    pCurrTrackData = &localdata[pCar->nCurrChunk];
    *pfTargetX = ( float )( ( dTempX + pCurrTrackData->pointAy[3].fY ) * pCurrTrackData->pointAy[1].fX +
                            ( dTempY + pCurrTrackData->pointAy[3].fX ) * pCurrTrackData->pointAy[0].fX +
                            ( dTempZ + pCurrTrackData->pointAy[3].fZ ) * pCurrTrackData->pointAy[2].fX );
    *pfTargetY = ( float )( ( dTempY + pCurrTrackData->pointAy[3].fX ) * pCurrTrackData->pointAy[0].fY +
                            ( dTempX + pCurrTrackData->pointAy[3].fY ) * pCurrTrackData->pointAy[1].fY +
                            ( dTempZ + pCurrTrackData->pointAy[3].fZ ) * pCurrTrackData->pointAy[2].fY );
    iCarLoopIdx = 0;
    fOwnSpeedForward = pCar->fFinalSpeed * tcos[pCar->nActualYaw & 0x3FFF];
    if ( numcars > 0 ) // Main loop: check all cars for collision threats
    {
        iCarIdx = 0;
        do
        {
            iDriverIdx = pCar->iDriverIdx;
            TRAK_LEN = iTrakLen;
            if ( iDriverIdx == iCarLoopIdx || ( char )Car[iCarIdx].byLives <= 0 )
                goto LABEL_67;
            iChunkDiff = Car[iCarIdx].nCurrChunk - pCar->nCurrChunk;
            iNormalizedChunkDiff = iChunkDiff;
            if ( iChunkDiff < 0 )
                iNormalizedChunkDiff = iChunkDiff + iTrakLen;
            if ( iTrakLen / 2 < iNormalizedChunkDiff )
                iNormalizedChunkDiff -= iTrakLen;
            dOtherCarSpeed = Car[iCarIdx].fFinalSpeed * tcos[Car[iCarIdx].nActualYaw & 0x3FFF];
            TRAK_LEN = iTrakLen;
            fOtherCarSpeed = ( float )dOtherCarSpeed;
            if ( Car[iCarIdx].iControlType != 3 || fOwnSpeedForward == fOtherCarSpeed ||
                 fabs( ( double )iNormalizedChunkDiff / ( fOwnSpeedForward - fOtherCarSpeed ) ) >= 0.2f ||
                 !linevalid( pCar->nCurrChunk, pCar->pos.fY, Car[iCarIdx].pos.fY ) )
            {
                goto LABEL_67; // Check if car is AI-controlled and within collision range
            }
            iTrakLenTemp = TRAK_LEN;
            if ( iNormalizedChunkDiff <= 0 )
            {
                if ( iNormalizedChunkDiff >= 0 )
                {
                    fDistance = Car[iCarIdx].pos.fX - pCar->pos.fX;
                }
                else
                {
                    iOtherCarChunk = Car[iCarIdx].nCurrChunk;
                    fNegDistance = -( localdata[iOtherCarChunk].fTrackHalfLength - Car[iCarIdx].pos.fX );
                    dTempDistance = fNegDistance - ( localdata[pCar->nCurrChunk].fTrackHalfLength + pCar->pos.fX );
                    for ( i = 1;; ++i )
                    {
                        ++iOtherCarChunk;
                        fDistance = ( float )dTempDistance;
                        if ( i >= ( int )abs( iNormalizedChunkDiff ) )
                            break;
                        if ( iOtherCarChunk >= TRAK_LEN )
                            iOtherCarChunk -= TRAK_LEN;
                        dTempDistance = fDistance - 2.0 * localdata[iOtherCarChunk].fTrackHalfLength;
                    }
                    iTrakLenTemp = TRAK_LEN;
                    if ( fDistance > 0.0 )
                        fDistance = 0.0;
                }
            }
            else
            {
                fDistFromChunk = localdata[pCar->nCurrChunk].fTrackHalfLength - pCar->pos.fX;
                iChunkIdx = pCar->nCurrChunk + 1;
                iCounter = 1;
                for ( fDistance =
                          localdata[Car[iCarIdx].nCurrChunk].fTrackHalfLength + Car[iCarIdx].pos.fX + fDistFromChunk;
                      iCounter < iNormalizedChunkDiff; fDistance = ( float )dDistanceCalc )
                {
                    if ( iChunkIdx >= TRAK_LEN )
                        iChunkIdx -= TRAK_LEN;
                    dDistanceCalc = 2.0 * localdata[iChunkIdx].fTrackHalfLength + fDistance;
                    ++iCounter;
                    ++iChunkIdx;
                }
                if ( fDistance < 0.0 )
                    fDistance = 0.0;
            }
            fCarWidth = 2.0f * CarBaseX;
            if ( fDistance < 0.0 )
            {
                fAdjustedDistance = fDistance + fCarWidth;
                iSideFlag = 0;
                if ( fAdjustedDistance > 0.0 )
                    fAdjustedDistance = 0.0;
            }
            else
            {
                fAdjustedDistance = fDistance - fCarWidth;
                iSideFlag = -1;
                if ( fAdjustedDistance < 0.0 )
                    fAdjustedDistance = 0.0;
            }
            dSpeedDiff = fOwnSpeedForward - fOtherCarSpeed;
            if ( fabs( dSpeedDiff ) >= 0.0001 )
            {
                fSpeedDiffCalc = ( float )dSpeedDiff;
                fTimeToCollision = fAdjustedDistance /
                                   ( 36.0f * fSpeedDiffCalc ); // Calculate time to collision based on relative speed
            }
            else
            {
                fTimeToCollision = -10000.0;
            }
            TRAK_LEN = iTrakLenTemp;
            if ( fabs( fTimeToCollision ) > 8.0 )
                goto LABEL_67;
            if ( iSideFlag )
            {
                if ( fTimeToCollision < 0.0 )
                {
                    if ( fTimeToCollision > ( double )fRightTime && fRightTime < 0.0 )
                    {
                        iRightCarIdx = iCarLoopIdx;
                        fRightTime = fTimeToCollision;
                    }
                }
                else if ( fTimeToCollision < ( double )fRightTime || fRightTime < 0.0 )
                {
                    iRightCarIdx = iCarLoopIdx;
                    fRightTime = fTimeToCollision;
                }
                goto LABEL_67;
            }
            if ( fTimeToCollision < 0.0 )
            {
                if ( fTimeToCollision <= ( double )fLeftTime || fLeftTime >= 0.0 )
                    goto LABEL_67;
            }
            else if ( fTimeToCollision >= ( double )fLeftTime && fLeftTime >= 0.0 )
            {
                goto LABEL_67;
            }
            iLeftCarIdx = iCarLoopIdx;
            fLeftTime = fTimeToCollision;
        LABEL_67:
            iTrakLen = TRAK_LEN;
            ++iCarIdx;
            ++iCarLoopIdx;
        } while ( iCarLoopIdx < numcars );
    }
    if ( pCar->iBobMode ) // Return results: left/right car indices and collision times
    {
        *piLeftCarIdx = iRightCarIdx;
        *piRightCarIdx = iLeftCarIdx;
        *pfLeftTime = fRightTime;
        pOutParam = pfRightTime;
        fOutValue = fLeftTime;
    }
    else
    {
        *piLeftCarIdx = iLeftCarIdx;
        *piRightCarIdx = iRightCarIdx;
        *pfLeftTime = fLeftTime;
        pOutParam = pfRightTime;
        fOutValue = fRightTime;
    }
    *pOutParam = fOutValue;
    TRAK_LEN = iTrakLen;
}


// Reuse recent targets until the next proximity scan.
void findnearcars( tCar *pCar, int *piLeftCarIdx, float *pfLeftTime, int *piRightCarIdx, float *pfRightTime,
                   float *pfTargetX, float *pfTargetY )
{
    int iDriverIdx;
    float fRightTargetTime;
    float fLeftTargetTime;

    iDriverIdx = pCar->iDriverIdx; // Check if this car should perform full collision detection this frame
    if ( iDriverIdx == nearcall[nearcarcheck][0] || iDriverIdx == nearcall[nearcarcheck][1] ||
         iDriverIdx == nearcall[nearcarcheck][2] ||
         iDriverIdx == nearcall[nearcarcheck][3] ) // Check against scheduled cars for this frame (load balancing)
    {
        findnearcarsforce( pCar, piLeftCarIdx, pfLeftTime, piRightCarIdx, pfRightTime, pfTargetX,
                           pfTargetY );       // Perform full collision detection and cache results
        pCar->iLeftTargetIdx = *piLeftCarIdx; // Cache collision detection results in car structure
        pCar->fLeftTargetTime = *pfLeftTime;
        pCar->iRightTargetIdx = *piRightCarIdx;
        pCar->fRightTargetTime = *pfRightTime;
        pCar->fTargetX = *pfTargetX;
        pCar->fTargetY = *pfTargetY;
    }
    else
    {
        *piLeftCarIdx = pCar->iLeftTargetIdx; // Use cached collision data from previous frame
        fLeftTargetTime = pCar->fLeftTargetTime;
        *piRightCarIdx = pCar->iRightTargetIdx;
        fRightTargetTime = pCar->fRightTargetTime;
        *pfTargetX = pCar->fTargetX;
        *pfTargetY = pCar->fTargetY;
        if ( *piLeftCarIdx != -1 ) // Update cached collision times by subtracting frame time
        {
            if ( fLeftTargetTime < 0.0 )
            {
                fLeftTargetTime =
                    fLeftTargetTime +
                    -0.02777777777777778f; // Subtract frame time (1/36 second is about 0.0278s for 36 FPS)
            }
            else
            {
                fLeftTargetTime = fLeftTargetTime + -0.02777777777777778f;
                if ( fLeftTargetTime < 0.0 ) // Clamp positive times to zero (collision imminent)
                    fLeftTargetTime = 0.0;
            }
        }
        if ( *piRightCarIdx != -1 )
        {
            if ( fRightTargetTime < 0.0 )
            {
                fRightTargetTime = fRightTargetTime + -0.02777777777777778f;
            }
            else
            {
                fRightTargetTime = fRightTargetTime + -0.02777777777777778f;
                if ( fRightTargetTime < 0.0 )
                    fRightTargetTime = 0.0;
            }
        }
        *pfLeftTime = fLeftTargetTime;
        *pfRightTime = fRightTargetTime;
        pCar->fLeftTargetTime = fLeftTargetTime;
        pCar->fRightTargetTime = fRightTargetTime;
        if ( *piLeftCarIdx >= 0 && Car[*piLeftCarIdx].nCurrChunk == -1 ) // Validate left target car is still on track
        {
            *piLeftCarIdx = -1; // Clear invalid left target (car removed from track)
            *pfLeftTime = -10000.0;
            pCar->iLeftTargetIdx = -1;
            pCar->fLeftTargetTime = -10000.0;
        }
        if ( *piRightCarIdx >= 0 &&
             Car[*piRightCarIdx].nCurrChunk == -1 ) // Validate right target car is still on track
        {
            *piRightCarIdx = -1; // Clear invalid right target (car removed from track)
            *pfRightTime = -10000.0;
            pCar->iRightTargetIdx = -1;
            pCar->fRightTargetTime = -10000.0;
        }
    }
}
