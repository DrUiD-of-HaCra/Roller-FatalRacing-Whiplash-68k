typedef struct
{
    int strategyAy[5];
    float fSteerSensitivity;
    float fSteerDamping;
    float fAvoidSensitivity;
    float fAvoidReaction;
    float fAvoidDistance;
} tCarStrategy;

static tCarStrategy CarStrategy[16] = //000A42E8
    { { { 20, 40, 40, 0, 2 }, 2.5f, 1.0f, 3.0f, 1.0f, 5000.0f },
      { { 50, 30, 10, 10, 0 }, 4.0f, 1.0f, 2.8f, 1.0f, 5000.0f },
      { { 70, 20, 5, 5, 0 }, 2.0f, 1.0f, 1.6f, 1.6f, 5000.0f },
      { { 90, 5, 0, 5, 0 }, 1.4f, 1.0f, 4.0f, 3.0f, 5000.0f },
      { { 10, 50, 35, 5, 2 }, 1.4f, 1.0f, 3.0999999f, 1.0f, 9000.0f },
      { { 30, 45, 5, 20, 0 }, 2.0f, 1.0f, 2.0f, 1.0f, 9000.0f },
      { { 10, 20, 70, 0, 4 }, 2.0f, 2.0f, 4.3000002f, 1.0f, 8000.0f },
      { { 30, 30, 5, 35, 2 }, 2.5f, 1.2f, 2.8f, 1.0f, 8000.0f },
      { { 25, 25, 25, 25, 40 }, 3.0f, 2.0f, 3.0f, 2.0f, 5000.0f },
      { { 20, 70, 5, 5, 0 }, 1.4f, 1.0f, 2.0f, 1.0f, 5000.0f },
      { { 70, 5, 5, 20, 0 }, 2.0f, 1.0f, 4.0f, 1.4f, 5000.0f },
      { { 15, 75, 5, 5, 0 }, 1.4f, 1.0f, 3.4000001f, 1.0f, 5000.0f },
      { { 70, 20, 10, 0, 0 }, 3.0f, 1.0f, 4.0f, 1.0f, 11000.0f },
      { { 85, 5, 5, 5, 0 }, 3.0f, 1.0f, 4.0f, 1.4f, 11000.0f },
      { { 20, 60, 5, 15, 0 }, 4.0f, 1.2f, 4.0f, 1.4f, 9000.0f },
      { { 20, 40, 0, 40, 1 }, 3.0f, 2.0f, 3.4000001f, 1.0f, 9000.0f } };

static const float CarBaseX = 660.79498f, CarBaseY = 371.75201f;

// Find the usable lane between the track boundaries.
void driverange( tCar *pCar, float *pfLeftLimit, float *pfRightLimit )
{
    int iCurrChunk;
    tTrackInfo *pTrackInfo;
    int iLeftSurfaceType;
    tData *pTrackData;
    int iRightSurfaceType;
    unsigned int iLaneType;
    double dTrackHalfWidth;
    double dLeftBoundary;
    unsigned int uiLeftLaneMarker;
    unsigned int uiRightLaneMarker;
    unsigned int uiCenterLaneMarker;
    int iRightSurfaceFlag;
    int iLeftSurfaceFlag;

    iCurrChunk = pCar->nCurrChunk;
    pTrackInfo = &TrackInfo[iCurrChunk];
    iLeftSurfaceType = pTrackInfo->iLeftSurfaceType;
    pTrackData = &localdata[iCurrChunk];
    if ( iLeftSurfaceType == 5 || iLeftSurfaceType == 6 ||
         iLeftSurfaceType == 9 ) // Check if left surface is wall/barrier (types 5,6,9)
        iLeftSurfaceFlag = -1;
    else
        iLeftSurfaceFlag = 0;
    iRightSurfaceType = pTrackInfo->iRightSurfaceType;
    if ( iRightSurfaceType == 5 || iRightSurfaceType == 6 ||
         iRightSurfaceType == 9 ) // Check if right surface is wall/barrier (types 5,6,9)
        iRightSurfaceFlag = -1;
    else
        iRightSurfaceFlag = 0;
    uiLeftLaneMarker = abs( TrakColour[pCar->nCurrChunk][0] ) & SURFACE_FLAG_SKIP_RENDER;
    uiCenterLaneMarker = abs( TrakColour[pCar->nCurrChunk][1] ) & SURFACE_FLAG_SKIP_RENDER;
    uiRightLaneMarker = abs( TrakColour[pCar->nCurrChunk][2] ) & SURFACE_FLAG_SKIP_RENDER;
    iLaneType = pCar->iLaneType;
    if ( !iLaneType ) // Lane type 0: Full track width driving (normal racing)
    {
        *pfLeftLimit = pTrackData->fTrackHalfWidth + pTrackInfo->fLShoulderWidth -
                       pCar->fCarHalfWidth; // Set left boundary: track edge + left shoulder - car width
        if ( iLeftSurfaceFlag ||
             uiCenterLaneMarker ) // If left wall/barrier or center lane marker, limit right boundary
        {
            *pfRightLimit = pTrackData->fTrackHalfWidth + pCar->fCarHalfWidth;
            return;
        }
        if ( iRightSurfaceFlag || uiRightLaneMarker )
        {
            *pfRightLimit = pCar->fCarHalfWidth - pTrackData->fTrackHalfWidth;
            return;
        }
        goto LABEL_21; // If right wall/barrier or right lane marker, limit left boundary
    }
    if ( iLaneType <= 1 ) // Lane type 1: Left lane driving only
    {                     // Left lane: adjust left boundary based on wall/lane marker
        if ( iLeftSurfaceFlag || uiLeftLaneMarker )
            dTrackHalfWidth = pTrackData->fTrackHalfWidth;
        else
            dTrackHalfWidth = pTrackData->fTrackHalfWidth + pTrackInfo->fLShoulderWidth;
        *pfLeftLimit = ( float )( dTrackHalfWidth - pCar->fCarHalfWidth );
        if ( iRightSurfaceFlag || uiRightLaneMarker )
        {
            *pfRightLimit = pCar->fCarHalfWidth - pTrackData->fTrackHalfWidth;
            return;
        }
    LABEL_21:
        *pfRightLimit = -pTrackData->fTrackHalfWidth - pTrackInfo->fRShoulderWidth +
                        pCar->fCarHalfWidth; // Default right boundary: track edge + right shoulder - car width
        return;
    }
    if ( iLaneType == 2 ) // Lane type 2: Right lane driving only
    {
        *pfRightLimit = -pTrackData->fTrackHalfWidth - pTrackInfo->fRShoulderWidth +
                        pCar->fCarHalfWidth; // Right lane: set right boundary to track edge + shoulder
        if ( iRightSurfaceFlag ||
             uiCenterLaneMarker ) // If right wall/barrier or center marker, use track center as left boundary
        {
            dLeftBoundary = -pTrackData->fTrackHalfWidth;
        }
        else
        {
            if ( iLeftSurfaceFlag || uiLeftLaneMarker )
            {
                *pfLeftLimit = pTrackData->fTrackHalfWidth - pCar->fCarHalfWidth;
                return;
            }
            dLeftBoundary = pTrackData->fTrackHalfWidth + pTrackInfo->fLShoulderWidth;
        }
        *pfLeftLimit = ( float )( dLeftBoundary - pCar->fCarHalfWidth );
    }
}

// Scale steering input across the dead zone and saturation range.
double interpolatesteer( float fSteeringInput, float fSaturationThreshold, float fDeadzoneThreshold, float fMaxOutput,
                         float fMinOutput )
{
    double dAbsInput;
    float fAbsInput;

    dAbsInput = fabs( fSteeringInput ); // Get absolute value of steering input
    fAbsInput = ( float )dAbsInput;
    if ( dAbsInput <= fSaturationThreshold ) // Check if input exceeds saturation threshold
    {                                        // Check if input is in deadzone
        if ( fAbsInput < ( double )fDeadzoneThreshold )
            return fMinOutput; // Return minimum output value (deadzone)
        return ( float )( ( ( fAbsInput - fDeadzoneThreshold ) * fMaxOutput -
                            ( fAbsInput - fSaturationThreshold ) * fMinOutput ) /
                          ( fSaturationThreshold -
                            fDeadzoneThreshold ) ); // Linear interpolation between deadzone and saturation
    }
    else
    {
        return fMaxOutput; // Return maximum output value (saturation)
    }
}

// Adjust steering to avoid nearby cars.
double avoid( int iCurrentCarIdx, int iTargetCarIdx, float fSteeringInput, float fMaxOutput, float fSaturationThreshold,
              float fDeadzoneThreshold, int *piOvertakeFlag )
{
    int iDriverOffset;
    double dTargetY;
    float fMinRange;
    float fMaxRange;
    float fCenterRange;
    float fTargetY;
    float fLowerBound;
    float fUpperBound;

    *piOvertakeFlag = 0; // Initialize collision flag to no collision
    if (
        iTargetCarIdx != -1 &&
        fSteeringInput <
            fabs(
                fSaturationThreshold ) ) // Check if target car exists and steering input is within saturation threshold
    {
        fUpperBound =
            CarBaseY + Car[iTargetCarIdx].fCarHalfWidth + 200.0f +
            Car[iTargetCarIdx].pos.fY; // Calculate upper avoidance boundary (car position + half width + safety margin)
        fLowerBound =
            -CarBaseY - Car[iTargetCarIdx].fCarHalfWidth + -200.0f +
            Car[iTargetCarIdx].pos.fY; // Calculate lower avoidance boundary (car position - half width - safety margin)
        if ( fMaxOutput < ( double )fUpperBound &&
             fMaxOutput > ( double )fLowerBound ) // Check if our car Y position is within avoidance zone
        {
            driverange( &Car[iTargetCarIdx], &fMinRange, &fMaxRange ); // Get driving range boundaries for target car
            iDriverOffset = iCurrentCarIdx +
                            Car[iTargetCarIdx].iDriverIdx;   // Calculate combined driver index for avoidance direction
            fCenterRange = ( fMinRange + fMaxRange ) * 0.5f; // Calculate center of driving range
            if ( ( iDriverOffset & 1 ) != 0 )                // Choose avoidance direction based on driver index parity
                dTargetY = Car[iTargetCarIdx].pos.fY + -100.0; // Odd driver index: avoid by going down (-100 offset)
            else
                dTargetY = Car[iTargetCarIdx].pos.fY + 100.0; // Even driver index: avoid by going up (+100 offset)
            fTargetY = ( float )dTargetY;
            if ( fTargetY <= ( double )fCenterRange )
            { // Adjust upper boundary to minimum range if needed
                if ( fUpperBound > ( double )fMinRange )
                {
                    fUpperBound = fMinRange;
                    if ( fSteeringInput > 0.0 && Car[iCurrentCarIdx].fFinalSpeed > 80.0 &&
                         Car[iCurrentCarIdx].fFinalSpeed >
                             Car[iTargetCarIdx].fFinalSpeed * tcos[Car[iTargetCarIdx].nActualYaw] +
                                 120.0 ) // Check for aggressive overtaking conditions (speed advantage)
                    {
                        *piOvertakeFlag = -1;
                    }
                }
                if ( fMaxOutput <= ( double )fUpperBound )
                    return ( float )interpolatesteer(
                        fSteeringInput, fSaturationThreshold, fDeadzoneThreshold, fMaxOutput,
                        fUpperBound ); // Return interpolated steering to avoid upper boundary
            }
            else
            { // Adjust lower boundary to maximum range if needed
                if ( fLowerBound < ( double )fMaxRange )
                {
                    fLowerBound = fMaxRange;
                    if ( fSteeringInput > 0.0 && Car[iCurrentCarIdx].fFinalSpeed > 80.0 &&
                         Car[iCurrentCarIdx].fFinalSpeed >
                             Car[iTargetCarIdx].fFinalSpeed * tcos[Car[iTargetCarIdx].nActualYaw] +
                                 120.0 ) // Check for aggressive overtaking conditions (speed advantage)
                    {
                        *piOvertakeFlag = -1;
                    }
                }
                if ( fMaxOutput >= ( double )fLowerBound )
                    return ( float )interpolatesteer(
                        fSteeringInput, fSaturationThreshold, fDeadzoneThreshold, fMaxOutput,
                        fLowerBound ); // Return interpolated steering to avoid lower boundary
            }
        }
    }
    return fMaxOutput; // No avoidance needed, return original steering value
}

// Test whether the projected paths intersect.
int checkintersect( double dCar1PosX, double dCar1PosY, double dAngleIdx1, double dCar2PosX, double dCar2PosY,
                    double dAngleIdx2, double dCarBaseX, double dCarBaseY )
{
    double dAngleDifference;
    double dCosAngle2; // rt2
    int iIntersects;
    double dCosAngle1; // rt1
    double dTransformedDistX1;
    double dTransformedDistY2;
    double dTransformedDistY1;
    double dTransformedDistX2;
    double dCosAngleDelta;
    double dSinAngleDelta;
    double dSinAngle2;
    double dSinAngle1;

    dAngleDifference =
        ( dAngleIdx1 - dAngleIdx2 ) *
        0.0003834951969714356; // Calculate angle difference between two cars (convert from angle indices to radians)
    dCosAngleDelta =
        cos( dAngleDifference ); // Calculate trigonometric values for angle difference (rotation matrix components)
    dSinAngleDelta = sin( dAngleDifference );
    dCosAngle2 =
        cos( dAngleIdx2 * 0.0003834951969714356 ); // Calculate trigonometric values for second car's orientation
    dSinAngle2 = sin( dAngleIdx2 * 0.0003834951969714356 );
    dTransformedDistX1 = ( dCar1PosX - dCar2PosX ) * dCosAngle2 +
                         ( dCar1PosY - dCar2PosY ) *
                             dSinAngle2; // Transform car position difference into second car's local coordinate system
    dTransformedDistY1 = dCosAngle2 * ( dCar1PosY - dCar2PosY ) + ( dCar2PosX - dCar1PosX ) * dSinAngle2;
    iIntersects = 0; // Initialize intersection result (0 = no intersection, -1 = intersection found)
    if ( fabs( dCosAngleDelta * dCarBaseX - dSinAngleDelta * dCarBaseY + dTransformedDistX1 ) <= dCarBaseX &&
         fabs( dCarBaseY * dCosAngleDelta + dSinAngleDelta * dCarBaseX + dTransformedDistY1 ) <=
             dCarBaseY ) // Test intersection for first car's corner (+X, +Y) against second car's bounding box
    {
        iIntersects = -1;
    }
    if ( fabs( dCosAngleDelta * dCarBaseX - dSinAngleDelta * -dCarBaseY + dTransformedDistX1 ) <= dCarBaseX &&
         fabs( -dCarBaseY * dCosAngleDelta + dSinAngleDelta * dCarBaseX + dTransformedDistY1 ) <=
             dCarBaseY ) // Test intersection for first car's corner (+X, -Y) against second car's bounding box
    {
        iIntersects = -1;
    }
    if ( fabs( dCosAngleDelta * -dCarBaseX - dSinAngleDelta * dCarBaseY + dTransformedDistX1 ) <= dCarBaseX &&
         fabs( -dCarBaseX * dSinAngleDelta + dCarBaseY * dCosAngleDelta + dTransformedDistY1 ) <=
             dCarBaseY ) // Test intersection for first car's corner (-X, +Y) against second car's bounding box
    {
        iIntersects = -1;
    }
    if ( fabs( dCosAngleDelta * -dCarBaseX - dSinAngleDelta * -dCarBaseY + dTransformedDistX1 ) <= dCarBaseX &&
         fabs( -dCarBaseX * dSinAngleDelta + dCosAngleDelta * -dCarBaseY + dTransformedDistY1 ) <=
             dCarBaseY ) // Test intersection for first car's corner (-X, -Y) against second car's bounding box
    {
        iIntersects = -1;
    }
    if ( fabs( dTransformedDistX1 ) <= dCarBaseX &&
         fabs( dTransformedDistY1 ) <=
             dCarBaseY ) // Test if first car's center point is inside second car's bounding box
        iIntersects = -1;
    //HIBYTE(dSinAngleDelta) ^= 0x80u;              // Flip sign of sine component to reverse transformation direction
    dSinAngleDelta = -dSinAngleDelta;
    dCosAngle1 =
        cos( dAngleIdx1 * 0.0003834951969714356 ); // Calculate trigonometric values for first car's orientation
    dSinAngle1 = sin( dAngleIdx1 * 0.0003834951969714356 );
    dTransformedDistX2 = ( dCar2PosX - dCar1PosX ) * dCosAngle1 +
                         ( dCar2PosY - dCar1PosY ) *
                             dSinAngle1; // Transform car position difference into first car's local coordinate system
    dTransformedDistY2 = dCosAngle1 * ( dCar2PosY - dCar1PosY ) + ( dCar1PosX - dCar2PosX ) * dSinAngle1;
    if ( fabs( dCosAngleDelta * dCarBaseX - dSinAngleDelta * dCarBaseY + dTransformedDistX2 ) <= dCarBaseX &&
         fabs( dSinAngleDelta * dCarBaseX + dCarBaseY * dCosAngleDelta + dTransformedDistY2 ) <=
             dCarBaseY ) // Test intersection for second car's corner (+X, +Y) against first car's bounding box
    {
        iIntersects = -1;
    }
    if ( fabs( dCosAngleDelta * dCarBaseX - dSinAngleDelta * -dCarBaseY + dTransformedDistX2 ) <= dCarBaseX &&
         fabs( -dCarBaseY * dCosAngleDelta + dSinAngleDelta * dCarBaseX + dTransformedDistY2 ) <=
             dCarBaseY ) // Test intersection for second car's corner (+X, -Y) against first car's bounding box
    {
        iIntersects = -1;
    }
    if ( fabs( dCosAngleDelta * -dCarBaseX - dSinAngleDelta * dCarBaseY + dTransformedDistX2 ) <= dCarBaseX &&
         fabs( -dCarBaseX * dSinAngleDelta + dCarBaseY * dCosAngleDelta + dTransformedDistY2 ) <=
             dCarBaseY ) // Test intersection for second car's corner (-X, +Y) against first car's bounding box
    {
        iIntersects = -1;
    }
    if ( fabs( dCosAngleDelta * -dCarBaseX - dSinAngleDelta * -dCarBaseY + dTransformedDistX2 ) <= dCarBaseX &&
         fabs( -dCarBaseX * dSinAngleDelta + dCosAngleDelta * -dCarBaseY + dTransformedDistY2 ) <=
             dCarBaseY ) // Test intersection for second car's corner (-X, -Y) against first car's bounding box
    {
        iIntersects = -1;
    }
    if ( fabs( dTransformedDistX2 ) <= dCarBaseX &&
         fabs( dTransformedDistY2 ) <=
             dCarBaseY ) // Test if second car's center point is inside first car's bounding box
        return -1;
    return iIntersects;
}

// Advance the race random sequence.
int ROLLERrandRaw( void )
{
    ++g_ullRandDraws;
    g_uiRandState = g_uiRandState * 1103515245u + 12345u;
    return ( int )( ( g_uiRandState >> 16 ) & 0x7FFFu );
}

// Scale the upper random bits to a bounded range.
int GetHighOrderRand( int iRange, int iRandValue )
{
    int64 llProduct = ( int64 )iRange * iRandValue;
    return ( int )( llProduct >> ROLLER_RAND_BITS );
}

// Check whether a lateral path fits the current track section.
bool linevalid( int iChunkIdx, float fStartCoord, float fEndCoord )
{
    tData *pData;
    tTrackInfo *pTrackInfo;
    unsigned int uiStartRegion;
    unsigned int uiEndRegion;
    bool iValidResult;
    int iRightSurfaceType;
    bool iRightBarierPresent; // ebp
    int iLeftSurfaceType;
    bool iLeftBarierPresent;
    unsigned int iNotRendered;

    pData = &localdata[iChunkIdx];
    pTrackInfo = &TrackInfo[iChunkIdx];

    // Classify start coordinate relative to track boundaries
    if ( fStartCoord <= ( double )pData->fTrackHalfWidth )
    {
        if ( -pData->fTrackHalfWidth <= fStartCoord )
            uiStartRegion = 1; // inside track boundaries
        else
            uiStartRegion = 2; // outside track (negative side)
    }
    else
    {
        uiStartRegion = 0; // outside track (positive side)
    }
    if ( fEndCoord <= ( double )pData->fTrackHalfWidth )
    {
        if ( -pData->fTrackHalfWidth <= fEndCoord )
            uiEndRegion = 1; // inside track boundaries
        else
            uiEndRegion = 2; // outside track (negative side)
    }
    else
    {
        uiEndRegion = 0; // outside track (positive side)
    }

    // If both points are in the same region, line doesn't cross track boundaries
    iValidResult = true;
    if ( uiStartRegion == uiEndRegion )
        return iValidResult;

    // Check surface types that block visibility
    iRightSurfaceType = pTrackInfo->iLeftSurfaceType;
    if ( iRightSurfaceType == 5 || iRightSurfaceType == 6 || iRightSurfaceType == 9 )
        iRightBarierPresent = true; // surface blocks visibility
    else
        iRightBarierPresent = false;

    iLeftSurfaceType = pTrackInfo->iRightSurfaceType;
    if ( iLeftSurfaceType == 5 || iLeftSurfaceType == 6 || iLeftSurfaceType == 9 )
        iLeftBarierPresent = true; // surface blocks visibility
    else
        iLeftBarierPresent = false;

    // Check if invisible
    iNotRendered = abs( TrakColour[iChunkIdx][TRAK_COLOUR_CENTER] ) & SURFACE_FLAG_SKIP_RENDER;

    // Determine line validity based on region crossing and surface blocking
    if ( !uiStartRegion ) // start outside positive side
    {
        if ( !uiEndRegion ) // both outside positive (shouldn't happen)
            return iValidResult;
        if ( uiEndRegion > 1 ) // end outside negative side
        {
            // Line crosses entire track, blocked if any barriers present and track rendered
            if ( !iRightBarierPresent && !iLeftBarierPresent && !iNotRendered )
                return iValidResult; // valid if no barriers and rendered
            return 0;
        }
        goto CHECK_LEFT_SURFACE; // Start outside positive, end inside track
    }

    if ( uiStartRegion <= 1 ) // start inside track
    {
        if ( uiEndRegion )
        {
            if ( uiEndRegion != 2 || !iLeftBarierPresent )
                return iValidResult; // valid if crossing to unblocked left surface
            return false;
        }
    CHECK_LEFT_SURFACE:
        // start on track, end outside positive - check right surface
        if ( iRightBarierPresent )
            return false; // valid if right surface missing
        return iValidResult;
    }

    // Start=2 = outside negative side
    if ( !uiEndRegion ) // end outside positive
    {
        // Line crosses entire track, blocked if no barriers and not rendered
        if ( !iRightBarierPresent && !iLeftBarierPresent && !iNotRendered )
            return iValidResult; // valid if no barriers and rendered
        return false;
    }

    if ( uiEndRegion != 1 ) // end not inside track
        return iValidResult;

    // Start outside negative, end inside - check left surface
    if ( iLeftBarierPresent )
        return false; // valid if left surface missing
    return iValidResult;
}

float levels[7] = { 100.0f, 97.0f, 94.0f, 90.0f, 85.0f, 80.0f, -1.0f };                //000A4290
float mineff[6] = { 1.0f, 0.95999998f, 0.92000002f, 0.88f, 0.83999997f, 0.80000001f }; //000A42AC
int flipst[6] = { 0, 20, 40, 60, 80, 100 };                                            //000A42C4
int level = 3;                                                                         //000A42DC

// Choose a defensive steering correction for a rival.
double block( int iCarIdx, float fSteeringInput, float fMaxOutput, float fSaturationThreshold,
              float fDeadzoneThreshold )
{
    if ( iCarIdx == -1 )
        return fMaxOutput;
    else
        return ( float )interpolatesteer( fSteeringInput, fSaturationThreshold, fDeadzoneThreshold, fMaxOutput,
                                          Car[iCarIdx].pos.fY );
}

// Update the driver's strategy for the next stretch.
void changestrategy( tCar *pCar )
{
    tCarStrategy *pStrategyData;
    int iOldStrategy;
    int iRandStrategy;
    int iRandProbability;
    int iSelectedStrategy;
    int iProbabilityRemaining;
    int *piStrategyIterator;
    int iCurrentProbability; // ebp
    int iRandFlip;
    int iRandRevenge;
    unsigned int uiRacePosition;
    int iRevengeProbability;
    int iRandRevengeCheck;
    uint8 byCarDesignIdx; // dl
    int iRandRevengeAlt;
    uint8 byCarDesignCopy; // bl

    pStrategyData = &CarStrategy[pCar->iDriverIdx]; // Get strategy data for this driver (40 bytes per driver)
    if ( pCar->nChangeMateCooldown )                // Skip strategy change if cooldown timer active
        return;
    iOldStrategy = pCar->iSelectedStrategy;
    if ( pCar->fTotalRaceTime > 40.0 ) // Only allow strategy changes after 40 seconds of race time
    {
        iRandStrategy = ROLLERrandRaw( );
        if ( GetHighOrderRand( 800, iRandStrategy ) == 100 ) // 1 in 800 chance
        {
            iRandProbability = ROLLERrandRaw( );
            iSelectedStrategy = 0;
            iProbabilityRemaining =
                GetHighOrderRand( 100, iRandProbability ); // Select strategy based on probability table (0-99 random)
            for ( piStrategyIterator = ( int * )pStrategyData; iProbabilityRemaining >= *piStrategyIterator;
                  ++iSelectedStrategy )
            {
                iCurrentProbability = *piStrategyIterator++;
                iProbabilityRemaining -= iCurrentProbability;
            }
            if ( pCar->byRacePosition < 4u &&
                 iSelectedStrategy == 2 ) // Front runners (positions 0-3) cannot use strategy 2, downgrade to 1
                iSelectedStrategy = 1;
            pCar->iSelectedStrategy = iSelectedStrategy;
            if ( iSelectedStrategy )
            {
                iRandFlip = ROLLERrandRaw( );
                if ( GetHighOrderRand( 100, iRandFlip ) <
                     flipst[level] ) // Chance to flip aggressive strategy back to normal based on level
                    pCar->iSelectedStrategy = 0;
            }
            // CHEAT_MODE_DEATH_MODE
            if ( ( cheat_mode & CHEAT_MODE_DEATH_MODE ) != 0 ) // Death mode forces normal strategy (no aggression)
                pCar->iSelectedStrategy = 0;
        }
        iRandRevenge = ROLLERrandRaw( );
        if ( GetHighOrderRand( 720, iRandRevenge ) != 250 )
            goto LABEL_39; // 1 in 720 chance for revenge mode consideration
        // CHEAT_MODE_DEATH_MODE
        if ( ( cheat_mode & CHEAT_MODE_DEATH_MODE ) != 0 || level < 4 )
        {
            uiRacePosition = pCar->byRacePosition;
            if ( uiRacePosition >= 7 )
            {
                // CHEAT_MODE_DEATH_MODE
                if ( ( cheat_mode & CHEAT_MODE_DEATH_MODE ) != 0 )
                    iRevengeProbability =
                        50 * uiRacePosition - 250; // Death mode: simple position-based revenge (50 * pos - 250)
                else
                    iRevengeProbability = ( int )( pStrategyData->strategyAy[4] * ( uiRacePosition - level ) ) / 2 +
                                          uiRacePosition -
                                          level; // Normal mode: complex revenge based on strategy data and position
            }
            else
            {
                iRevengeProbability = -1;
            }
            iRandRevengeCheck = ROLLERrandRaw( );
            if ( GetHighOrderRand( 1000, iRandRevengeCheck ) < iRevengeProbability )
            { // Trigger revenge speech if same car design as player (not in clones mode)
                // CHEAT_MODE_CLONES
                if ( player_type != 2 && ( cheat_mode & CHEAT_MODE_CLONES ) == 0 && !pCar->iBobMode &&
                     pCar->byCarDesignIdx == Car[player1_car].byCarDesignIdx )
                {
                    byCarDesignIdx = pCar->byCarDesignIdx;
                    if ( byCarDesignIdx <= 7u )
                    {
                        ( void )0;
                        ( void )0; // SOUND_SAMPLE_REVERST
                    }
                }
                pCar->iBobMode = -1; // Activate revenge mode (-1)
                goto LABEL_39;
            }
        }
        else
        {
            iRandRevengeAlt = ROLLERrandRaw( );
            if ( GetHighOrderRand( 1000, iRandRevengeAlt ) <
                 pStrategyData->strategyAy[4] ) // Advanced levels (4+): use strategy data for revenge probability
            {
                // CHEAT_MODE_CLONES
                if ( player_type != 2 && ( cheat_mode & CHEAT_MODE_CLONES ) == 0 && !pCar->iBobMode &&
                     pCar->byCarDesignIdx == Car[player1_car].byCarDesignIdx && pCar->byCarDesignIdx <= 7u )
                {
                    ( void )0;
                    ( void )0; // SOUND_SAMPLE_REVERST
                }
                pCar->iBobMode = -1;
                goto LABEL_39;
            }
        }
        pCar->iBobMode = 0;
    LABEL_39:
        if ( winner_mode ) // Winner mode disables revenge/aggression
            pCar->iBobMode = 0;
    }
    if ( iOldStrategy != pCar->iSelectedStrategy ) // If strategy changed, play speech and set cooldown timer
    {
        // CHEAT_MODE_CLONES
        if ( player_type != 2 && ( cheat_mode & 0x4000 ) == 0 &&
             pCar->byCarDesignIdx == Car[player1_car].byCarDesignIdx )
        {
            byCarDesignCopy = pCar->byCarDesignIdx;
            if ( byCarDesignCopy <= 7u )
            {
                ( void )0;
                ( void )0;
            }
        }
        pCar->nChangeMateCooldown = 1080; // Set 1080 frame cooldown (18 seconds at 60 FPS)
    }
}

// Select a racing line for the current driver.
void changeline( tCar *pCar )
{
    int iCurrChunk;
    tData *pData;
    int iRandValue;
    int iRandForPos;
    int iTargetLine; // ebp
    int iChangeSuccess;
    int iPrevTargetLine;
    int iRandNewLine;

    iCurrChunk = pCar->nCurrChunk;
    pData = &localdata[iCurrChunk];
    if ( pCar->iAITargetLine == -1 ) // Check if car needs to select a new AI driving line
    {                                // Check if center line marker is disabled (bit 24)
        if ( ( TrakColour[iCurrChunk][1] & SURFACE_FLAG_PIT_ZONE ) == 0 )
        { // Cars in 6th place or lower have reduced aggression
            if ( pCar->byRacePosition >= 6u )
            {
                iRandForPos = ROLLERrandRaw( );
                if ( GetHighOrderRand( 720, iRandForPos ) != 100 )
                    goto LABEL_13; // 1 in 720 chance for line change when in poor position
                goto LABEL_7;
            }
        LABEL_12:
            pCar->iAITargetLine = 3; // Set target line to 3 (conservative choice for front runners)
            goto LABEL_13;
        }
        if ( pCar->iAITargetCar != -1 &&
             pCar->fHealth < 60.0 ) // If targeting another car and low health, stay defensive
        {
            pCar->iAITargetLine = 0;
            goto LABEL_13;
        }
        if ( !pCar->iAICurrentLine ) // Check if car is not currently on an AI line
        {
            if ( pCar->byRacePosition >= 6u )
            {
            LABEL_7:
                iRandValue = ROLLERrandRaw( );                           // Select random AI line (0-3 modulo operation)
                pCar->iAITargetLine = GetHighOrderRand( 4, iRandValue ); // (iRandValue) >> 13;
                goto LABEL_13;
            }
            goto LABEL_12;
        }
    }
LABEL_13:
    iTargetLine = pCar->iAITargetLine;
    iChangeSuccess = 0;
    if ( iTargetLine != -1 &&
         linevalid( pCar->nCurrChunk, pCar->pos.fY,
                    *( &pData->fAILine1 + iTargetLine ) ) ) // Check if target line is valid at current position
    {
        iPrevTargetLine = pCar->iAITargetLine;
        pCar->iAITargetLine = -1; // Successfully switch to target line, clear target
        iChangeSuccess = -1;
        pCar->iAICurrentLine = iPrevTargetLine;
    }
    if ( !iChangeSuccess &&
         !linevalid( pCar->nCurrChunk, pCar->pos.fY,
                     *( &pData->fAILine1 +
                        pCar->iAICurrentLine ) ) ) // If current line invalid and no change made, pick new random line
    {
        iRandNewLine = ROLLERrandRaw( );
        pCar->iAITargetLine = GetHighOrderRand( 4, iRandNewLine ); // (iRandNewLine) >> 13;
    }
}

// Update throttle and steering for a computer driver.
void autocar2( tCar *pCar )
{

    tCarStrategy *pStrategy; // ebp
    int iCountdown;
    int iCurrChunk;
    double dAIMaxSpeed;
    int iHumanBestPosition;
    int iCarIdx;
    int iLoopIdx;
    int iCarArrayIdx;
    int byRacePosition;
    int iPositionDifference;
    double dSpeedAdjustment;
    double dSpeedReduction;
    int iCurrentPosition;
    double dReducedSpeed;
    double dSpeedDifference;
    int iSelectedStrategy;
    double dTargetReducedSpeed;
    double dSpeedDelta;
    uint8 byCurrentRacePos; // bl
    int iCurrentChunk;
    int iRandomPitStop;
    int iPitStopTaken;
    int iCarLoopIdx;
    int iChunkForPitStop;
    int iPrevChunk;
    int iPlayerType;
    double dAvoidanceY;
    int iAITargetCar;
    float fInterpolatedY;
    int iTargetAngle;
    double dAvoidanceResult;
    double dYPositionDiff;
    double dTargetCarSpeed;
    double dSpeedDiffCalc;
    //__int16 nFPUStatus; // fps
    double dCalculatedAngle;
    int iSteeringSensitivity;
    int iRandomValue;
    double fRPMRatio;
    float fRightTime;
    float fLeftTime;
    int iLeftCarIdx;
    float fTargetY;
    int iRightCarIdx;
    float fTargetX;
    int iActionFlag;
    float fDeltaX;
    float fDeltaXCopy;
    float fDragCoefficient;
    float fStrategyParam1;
    float fDeltaYCopy;
    float fSteerSensitivity;
    float fStrategyA1;
    float fSteerSensitivity_1;
    float fStrategyA0_3;
    float fTrackDistance;
    float fStrategyParam2;
    float fCalculatedY;
    float fLeftInterpolated;
    float fDeltaY;
    float fRightInterpolated;
    float fDefensiveY;
    float fForwardSpeed;
    int iAccelerationControl;
    int iPitZoneFlag;
    int iLastLapFlag;
    float fMaxEngineSpeed;
    tCarEngine *pEngine;
    int iDistanceToTarget;
    int iAITargetSpeed;
    float fTargetSteerY;
    int iPitStopTarget;
    int iAIThrottleControl;
    int iHumanCarIdx;

    iActionFlag = 0;
    pEngine = &CarEngines.engines[pCar->byCarDesignIdx]; // Initialize car engine and strategy pointers
    pStrategy = &CarStrategy[pCar->iDriverIdx];
    fDragCoefficient = pEngine->fDragCoefficient;
    iCountdown = pCar->iAIUpdateTimer - 1;
    fMaxEngineSpeed = pEngine->pSpds[pEngine->iNumGears - 1];
    pCar->iAIUpdateTimer = iCountdown;
    if ( iCountdown >= 0 )
        return;
    changestrategy( pCar );
    changeline( pCar );
    iCurrChunk = pCar->nCurrChunk;
    dAIMaxSpeed = localdata[iCurrChunk].fAIMaxSpeed; // Calculate AI maximum speed based on track chunk
    //_CHP();
    //LOBYTE(iCurrChunk) = HIBYTE(TrakColour[iCurrChunk][1]);
    iAITargetSpeed = ( int )dAIMaxSpeed;
    if ( ( TrakColour[iCurrChunk][1] & SURFACE_FLAG_AI_MAX_SPEED ) == 0 )
    {
        //if ((iCurrChunk & 0x10) == 0) {
        if ( !winner_mode )
        {
            fMaxEngineSpeed =
                fMaxEngineSpeed * levels[level] * 0.01f; // Apply difficulty level scaling to AI maximum speed
            if ( ( double )iAITargetSpeed > fMaxEngineSpeed )
            {
                //_CHP();
                iAITargetSpeed = ( int )fMaxEngineSpeed;
            }
        }
        //LODWORD(fDeltaX) = 2 * pCar->byRacePosition;
        iHumanBestPosition = 1000;
        if ( pCar->fTotalRaceTime <= 80.0 - ( double )( 2 * pCar->byRacePosition ) )
            //if (pCar->fTotalRaceTime <= 80.0 - (double)SLODWORD(fDeltaX))
            goto LABEL_18;
        iHumanCarIdx = -1;
        iCarIdx = 0;
        if ( numcars > 0 ) // Find human player with best race position for AI targeting
        {
            iLoopIdx = 0;
            iCarArrayIdx = 0;
            do
            {
                if ( human_control[iLoopIdx] )
                {
                    byRacePosition = Car[iCarArrayIdx].byRacePosition;
                    if ( byRacePosition < iHumanBestPosition )
                    {
                        iHumanCarIdx = iCarIdx;
                        iHumanBestPosition = byRacePosition;
                    }
                }
                ++iLoopIdx;
                ++iCarIdx;
                ++iCarArrayIdx;
            } while ( iCarIdx < numcars );
        }
        if ( iHumanCarIdx == -1 )
            goto LABEL_18;
        iPositionDifference =
            ( char )pCar->byLapNumber * TRAK_LEN + pCar->nCurrChunk -
            ( TRAK_LEN * ( char )Car[iHumanCarIdx].byLapNumber +
              Car[iHumanCarIdx].nCurrChunk ); // Calculate position difference between AI car and leading human player
        if ( iPositionDifference < 80 )
        {
            if ( iPositionDifference <= 20 )
            { // Special logic for car design 13 (boss car) - reduce speed when near human player
            LABEL_18:
                if ( pCar->byCarDesignIdx == 13 )
                {
                    iCurrentPosition = pCar->byRacePosition;
                    if ( iCurrentPosition < iHumanBestPosition && iCurrentPosition + 4 >= iHumanBestPosition )
                    {
                        if ( Car[iHumanCarIdx].fFinalSpeed <= 200.0 )
                        {
                            dReducedSpeed = Car[iHumanCarIdx].fFinalSpeed + -20.0;
                            //_CHP();
                            iAITargetSpeed = ( int )dReducedSpeed;
                        }
                        else
                        {
                            iAITargetSpeed = 100;
                        }
                    }
                }
                goto LABEL_24;
            }
            //LODWORD(fDeltaX) = iPositionDifference - 20;
            dSpeedReduction = ( double )( iPositionDifference - 20 ) * mineff[level];
            //LODWORD(fDeltaX) = iPositionDifference - 80;
            dSpeedAdjustment =
                ( ( double )( iPositionDifference - 80 ) - dSpeedReduction ) * -0.016666668 * ( double )iAITargetSpeed;
        }
        else
        {
            dSpeedAdjustment = ( double )iAITargetSpeed * mineff[level];
        }
        //_CHP();
        iAITargetSpeed = ( int )dSpeedAdjustment;
        goto LABEL_18;
    }
LABEL_24:
    if ( pCar->iBobMode )
    {
        if ( tcos[pCar->nYaw] > 0.0 )
        LABEL_28:
            iAITargetSpeed = 25;
    }
    else if ( tcos[pCar->nYaw] < 0.0 )
    {
        goto LABEL_28;
    }
    dSpeedDifference = ( double )iAITargetSpeed - pCar->fFinalSpeed;
    //_CHP();
    iAIThrottleControl = ( int )dSpeedDifference;
    iAccelerationControl = ( int )dSpeedDifference;
    findnearcars( pCar, &iLeftCarIdx, &fLeftTime, &iRightCarIdx, &fRightTime, &fTargetX,
                  &fTargetY ); // Find nearby cars for collision avoidance and targeting
    iSelectedStrategy = pCar->iSelectedStrategy;
    if ( pCar->fHealth >= 30.0 ) // AI strategy selection based on car health and nearby cars
    {
        if ( iRightCarIdx == -1 || fRightTime < 0.0 )
        {
            if ( iLeftCarIdx != -1 && fLeftTime >= 0.0 )
            {
                if ( Car[iLeftCarIdx].fHealth < 25.0 && !finished_car[iLeftCarIdx] )
                    iSelectedStrategy = Car[iLeftCarIdx].fHealth > 0.0 &&
                                        ( ( uint8 )iRightCarIdx & ( pCar->iDriverIdx == 65534 ) & 0xFE ) == 0 &&
                                        pCar->fHealth >= 40.0;
                if ( human_control[iLeftCarIdx] && ( ( cheat_mode & 2 ) != 0 || pCar->byCarDesignIdx == 13 ) &&
                     Car[iLeftCarIdx].fHealth > 0.0 && !finished_car[iLeftCarIdx] )
                {
                    iSelectedStrategy = 1;
                    if ( pCar->byCarDesignIdx == 13 && fLeftTime < 3.0 )
                    {
                        dTargetReducedSpeed = Car[iLeftCarIdx].fFinalSpeed + -20.0;
                        //_CHP();
                        iAITargetSpeed = ( int )dTargetReducedSpeed;
                        dSpeedDelta = dTargetReducedSpeed - pCar->fFinalSpeed;
                        //_CHP();
                        iAccelerationControl = ( int )dSpeedDelta;
                    }
                }
            }
        }
        else
        {
            if ( Car[iRightCarIdx].fHealth < 25.0 && !finished_car[iRightCarIdx] )
            {
                if ( Car[iRightCarIdx].fHealth <= 0.0 ||
                     ( ( uint8 )iRightCarIdx & ( pCar->iDriverIdx == 65534 ) & 0xFE ) != 0 || pCar->fHealth < 40.0 )
                    iSelectedStrategy = 0;
                else
                    iSelectedStrategy = 3;
            }
            if ( human_control[iRightCarIdx] && ( ( cheat_mode & 2 ) != 0 || pCar->byCarDesignIdx == 13 ) &&
                 Car[iRightCarIdx].fHealth > 0.0 && !finished_car[iRightCarIdx] )
            {
                iSelectedStrategy = 3;
                iAccelerationControl = 1;
            }
        }
    }
    else
    {
        pCar->iSelectedStrategy = 0;
    }
    if ( iRightCarIdx != -1 && iSelectedStrategy == 3 && Car[iRightCarIdx].byDebugDamage )
        iSelectedStrategy = 0;
    if ( iLeftCarIdx != -1 && Car[iLeftCarIdx].byDebugDamage && iSelectedStrategy <= 3 )
        iSelectedStrategy = 0;
    if ( iLeftCarIdx != -1 && pCar->byRacePosition < 4u && pCar->byRacePosition - Car[iLeftCarIdx].byRacePosition > 2 &&
         !human_control[iLeftCarIdx] )
        iSelectedStrategy = 0;
    if ( iRightCarIdx != -1 )
    {
        byCurrentRacePos = pCar->byRacePosition;
        //left car check added by ROLLER, todo look at asm and see if correct
        if ( byCurrentRacePos < 4u && iLeftCarIdx != -1 && byCurrentRacePos - Car[iLeftCarIdx].byRacePosition > 2 &&
             !human_control[iLeftCarIdx] )
            iSelectedStrategy = 0;
    }
    if ( ( TrakColour[pCar->nCurrChunk][1] & SURFACE_FLAG_AI_FAST_STRAT ) ==
         0 ) // Check if car is in not in go fast zone
        iAIThrottleControl = iAccelerationControl;
    else
        iSelectedStrategy = 4;
    if ( winner_mode )
        iSelectedStrategy = 4;
    iCurrentChunk = pCar->nCurrChunk;
    iPitZoneFlag = TrakColour[iCurrentChunk][1] & SURFACE_FLAG_PIT_ZONE;
    iLastLapFlag = 0;
    if ( ( char )pCar->byLapNumber == NoOfLaps && TRAK_LEN - iCurrentChunk < 200 )
        iLastLapFlag = -1;
    if ( death_race )
    {
        iLastLapFlag = -1;
        iPitZoneFlag = 0;
    }
    if ( !iPitZoneFlag || pCar->fHealth >= 60.0 || iLastLapFlag )
    {
        pCar->iAITargetCar = -1;
    }
    else if ( pCar->iAITargetCar == -1 )
    {
        iRandomPitStop = ROLLERrandRaw( ); // Select random pit stop target for AI car
        iPitStopTaken = 0;
        iPitStopTarget = stops[GetHighOrderRand( numstops, iRandomPitStop )];
        if ( numcars > 0 )
        {
            iCarLoopIdx = 0;
            do
            {
                if ( Car[iCarLoopIdx].iAITargetCar == iPitStopTarget )
                    iPitStopTaken = -1;
                ++iCarLoopIdx;
            } while ( iCarLoopIdx < numcars );
        }
        if ( !iPitStopTaken )
            pCar->iAITargetCar = iPitStopTarget;
    }
    if ( iPitZoneFlag && !pCar->iAICurrentLine && !iLastLapFlag )
    {
        iSelectedStrategy = pCar->fHealth >= 60.0 ? 0 : 5;
        if ( pCar->fHealth < 90.0 ) // Force pit stop strategy (5) if health is low and in pit zone
            iSelectedStrategy = 5;
    }
    if ( pCar->byDebugDamage )
        iSelectedStrategy = 5;
    if ( iSelectedStrategy == 5 )
    {
        iChunkForPitStop = pCar->nCurrChunk;
        if ( iChunkForPitStop != -1 )
        {
            if ( iPitZoneFlag )
            {
                iPrevChunk = iChunkForPitStop - 1;
                if ( iPrevChunk < 0 )
                    iPrevChunk = TRAK_LEN - 1;
                if ( !pCar->byPitLaneActiveFlag && ( TrakColour[iPrevChunk][1] & SURFACE_FLAG_PIT_ZONE ) == 0 )
                {
                    pCar->byPitLaneActiveFlag = -1;
                    iPlayerType = player_type;
                    pCar->nChangeMateCooldown = 1080;
                    if ( iPlayerType != 2 && ( cheat_mode & 0x4000 ) == 0 && player1_car != pCar->iDriverIdx &&
                         pCar->byCarDesignIdx == Car[player1_car].byCarDesignIdx && pCar->byCarDesignIdx <= 7u &&
                         readsample == writesample && lastsample < -18 )
                    {
                        ( void )0;
                        ( void )0; // SOUND_SAMPLE_TPITS
                    }
                }
            }
        }
    }
    switch ( iSelectedStrategy )
    {
        case 0:
            if ( iRightCarIdx != -1 && fRightTime >= 0.0 )
                goto LABEL_175;
            if ( iLeftCarIdx != pCar->iTrackedCarIdx )
                goto LABEL_154;
            goto LABEL_178;
        case 1:
            if ( iRightCarIdx != -1 && fRightTime >= 0.0 )
                goto LABEL_175;
            if ( iLeftCarIdx == pCar->iTrackedCarIdx && fLeftTime < 0.0 )
                goto LABEL_178;
            if ( iLeftCarIdx >= 0 && pCar->byCarDesignIdx == Car[iLeftCarIdx].byCarDesignIdx )
                goto LABEL_154;
            pCar->iTrackedCarIdx = -1;
            fStrategyParam1 = pStrategy->fSteerSensitivity;
            fStrategyParam2 = pStrategy->fSteerDamping;
            if ( iLeftCarIdx == -1 )
                fCalculatedY = fTargetY;
            else
                fCalculatedY = ( float )interpolatesteer( fLeftTime, fStrategyParam1, fStrategyParam2, fTargetY,
                                                          Car[iLeftCarIdx].pos.fY );
            fInterpolatedY = fCalculatedY;
            goto LABEL_156;
        case 2:
            if ( iRightCarIdx == -1 || fRightTime < 0.0 )
            {
                if ( iLeftCarIdx == pCar->iTrackedCarIdx && fLeftTime < 0.0 )
                {
                LABEL_178:
                    fTargetSteerY =
                        ( float )avoid( pCar->iDriverIdx, iLeftCarIdx, fLeftTime, fTargetY,
                                        pStrategy->fAvoidSensitivity, pStrategy->fAvoidReaction, &iActionFlag );
                }
                else
                {
                    //index check added by ROLLER
                    if ( iLeftCarIdx >= 0 && pCar->byCarDesignIdx == Car[iLeftCarIdx].byCarDesignIdx )
                    {
                    LABEL_154:
                        pCar->iTrackedCarIdx = -1;
                        goto LABEL_155;
                    }
                    pCar->iTrackedCarIdx = -1;
                    fStrategyA0_3 = pStrategy->fSteerSensitivity;
                    fStrategyA1 = pStrategy->fSteerDamping;
                    if ( iLeftCarIdx == -1 )
                        fDefensiveY = fTargetY;
                    else
                        fDefensiveY = ( float )interpolatesteer( fLeftTime, fStrategyA0_3, fStrategyA1, fTargetY,
                                                                 Car[iLeftCarIdx].pos.fY );

                    //index check added by ROLLER
                    if ( iLeftCarIdx == -1 )
                        dYPositionDiff = 0;
                    else
                        dYPositionDiff = pCar->pos.fY - Car[iLeftCarIdx].pos.fY;

                    fTargetSteerY = fDefensiveY;
                    if ( CarBaseY * 2.0 + -200.0 > fabs( dYPositionDiff ) && fLeftTime > 0.0 )
                    {
                        dTargetCarSpeed = Car[iLeftCarIdx].fFinalSpeed * 0.2;
                        //_CHP();
                        iAIThrottleControl = ( int )dTargetCarSpeed;
                        if ( ( int )dTargetCarSpeed < 80 )
                            iAIThrottleControl = 80;
                        if ( iAIThrottleControl > iAITargetSpeed )
                            iAIThrottleControl = iAITargetSpeed;
                        dSpeedDiffCalc = ( double )iAIThrottleControl - pCar->fFinalSpeed;
                        //_CHP();
                        iAIThrottleControl = ( int )dSpeedDiffCalc;
                    }
                }
            }
            else
            {
            LABEL_175:
                dAvoidanceResult = avoid( pCar->iDriverIdx, iRightCarIdx, fRightTime, fTargetY,
                                          pStrategy->fAvoidSensitivity, pStrategy->fAvoidReaction, &iActionFlag );
                pCar->iTrackedCarIdx = iRightCarIdx;
                fTargetSteerY = ( float )dAvoidanceResult;
            }
            break;
        case 3:
            pCar->iTrackedCarIdx = -1;
            if ( iRightCarIdx == -1 || fRightTime < 0.0 || fRightTime > ( double )fLeftTime && fLeftTime >= 0.0 ||
                 pCar->byCarDesignIdx == Car[iRightCarIdx].byCarDesignIdx )
            {
                if ( iLeftCarIdx == -1 || fLeftTime < 0.0 || fLeftTime > ( double )fRightTime && fRightTime >= 0.0 ||
                     pCar->byCarDesignIdx == Car[iLeftCarIdx].byCarDesignIdx )
                {
                LABEL_155:
                    fInterpolatedY = fTargetY;
                }
                else
                {
                    fSteerSensitivity = pStrategy->fSteerSensitivity;
                    fLeftInterpolated = ( float )interpolatesteer(
                        fLeftTime, fSteerSensitivity, pStrategy->fSteerDamping, fTargetY, Car[iLeftCarIdx].pos.fY );
                    fInterpolatedY = fLeftInterpolated;
                }
            LABEL_156:
                fTargetSteerY = fInterpolatedY;
            }
            else
            {
                fSteerSensitivity_1 = pStrategy->fSteerSensitivity;
                fRightInterpolated = ( float )interpolatesteer(
                    fRightTime, fSteerSensitivity_1, pStrategy->fSteerDamping, fTargetY, Car[iRightCarIdx].pos.fY );
                fTargetSteerY = fRightInterpolated;
                iAIThrottleControl = 1;
            }
            break;
        case 4:
            fTargetSteerY = fTargetY;
            pCar->iTrackedCarIdx = -1;
            break;
        case 5:
            if ( iRightCarIdx == -1 || fRightTime < 0.0 )
            {
                if ( iLeftCarIdx == pCar->iTrackedCarIdx )
                {
                    fTargetSteerY =
                        ( float )avoid( pCar->iDriverIdx, iLeftCarIdx, fLeftTime, fTargetY,
                                        pStrategy->fAvoidSensitivity, pStrategy->fAvoidReaction, &iActionFlag );
                }
                else
                {
                    pCar->iTrackedCarIdx = -1;
                    fTargetSteerY = fTargetY;
                }
            }
            else
            {
                dAvoidanceY = avoid( pCar->iDriverIdx, iRightCarIdx, fRightTime, fTargetY, pStrategy->fAvoidSensitivity,
                                     pStrategy->fAvoidReaction, &iActionFlag );
                pCar->iTrackedCarIdx = iRightCarIdx;
                fTargetSteerY = ( float )dAvoidanceY;
            }
            iAITargetCar = pCar->iAITargetCar;
            if ( iAITargetCar != -1 )
            {
                iDistanceToTarget = iAITargetCar - pCar->nCurrChunk;
                if ( iDistanceToTarget < 0 )
                    iDistanceToTarget += TRAK_LEN;
                if ( TRAK_LEN / 2 < iDistanceToTarget )
                    iDistanceToTarget -= TRAK_LEN;
                fForwardSpeed = pCar->fFinalSpeed * tcos[pCar->nActualYaw & 0x3FFF];
                fTrackDistance = localdata[pCar->nCurrChunk].fTrackHalfLength * 2.0f * ( float )iDistanceToTarget;
                if ( iDistanceToTarget < 0 || fabs( fTrackDistance / fForwardSpeed ) <
                                                  fDragCoefficient * 36.0 * fForwardSpeed / fMaxEngineSpeed )
                    iActionFlag = -1;
            }
            //if ((LODWORD(pCar->fFinalSpeed) & 0x7FFFFFFF) == 0)
            if ( fabs( pCar->fFinalSpeed ) == 0 )
                pCar->byDebugDamage = -1;
            if ( ( TrakColour[pCar->nCurrChunk][pCar->iLaneType] & SURFACE_FLAG_PIT ) == 0 && pCar->fFinalSpeed < 40.0 )
                iActionFlag = 0;
            break;
        default:
            break; // AI strategy selection: 0=Normal, 1=Aggressive, 2=Defensive, 3=Attack, 4=Fast, 5=Pits
    }
    if ( pCar->byDebugDamage )
        iActionFlag = -1;
    if ( iActionFlag )
        iAIThrottleControl = -1;
    fDeltaX = fTargetX - pCar->pos.fX;
    fDeltaY = fTargetSteerY - pCar->pos.fY;
    fDeltaXCopy = fDeltaX;
    fDeltaYCopy = fDeltaY;
    //if ((LODWORD(fDeltaX) & 0x7FFFFFFF) != 0 || (LODWORD(fDeltaY) & 0x7FFFFFFF) != 0) {
    if ( fabs( fDeltaX ) > FLT_EPSILON || fabs( fDeltaY ) > FLT_EPSILON )
    {
        dCalculatedAngle =
            atan2( fDeltaYCopy, fDeltaXCopy ) * 16384.0 / 6.28318530718; // Calculate steering angle to target position
        //_CHP();
        //LODWORD(fDeltaX) = (int)dCalculatedAngle;
        iTargetAngle = ( int )dCalculatedAngle & 0x3FFF;
    }
    else
    {
        iTargetAngle = 0;
        //LOWORD(iTargetAngle) = 0;
    }
    iSteeringSensitivity =
        ( ( int16 )iTargetAngle - pCar->nYaw ) & 0x3FFF; // Apply steering input with engine sensitivity limits
    if ( iSteeringSensitivity > 0x2000 )
        iSteeringSensitivity -= 0x4000;
    if ( iSteeringSensitivity < -pEngine->iSteeringSensitivity )
        iSteeringSensitivity = -pEngine->iSteeringSensitivity;
    if ( iSteeringSensitivity > pEngine->iSteeringSensitivity )
        iSteeringSensitivity = pEngine->iSteeringSensitivity;
    pCar->iSteeringInput = iSteeringSensitivity;
    if ( ( char )pCar->byGearAyMax == -1 ) // AI gear shifting and RPM control based on engine state
    {
        fRPMRatio = pCar->fRPMRatio;
        if ( fRPMRatio >= 0.1 )
        {
            if ( fRPMRatio < 0.9 )
            {
                iRandomValue = ROLLERrandRaw( );
                if ( GetHighOrderRand( 72, iRandomValue ) )
                {
                    iAIThrottleControl = pCar->byAIThrottleControl;
                }
                else
                {
                    iAIThrottleControl = -pCar->byAIThrottleControl;
                    pCar->byAIThrottleControl = iAIThrottleControl;
                }
            }
            else
            {
                pCar->byAIThrottleControl = -1;
                iAIThrottleControl = -1;
            }
        }
        else
        {
            pCar->byAIThrottleControl = 1;
            iAIThrottleControl = 1;
        }
    }
    //if (iAIThrottleControl > 0 && (LODWORD(pCar->fHealth) & 0x7FFFFFFF) == 0)
    if ( iAIThrottleControl > 0 && fabs( pCar->fHealth ) == 0 )
        iAIThrottleControl = -1;
    if ( champ_mode && !champ_go[pCar->iDriverIdx] )
        iAIThrottleControl = -1;
    if ( iAIThrottleControl <= 0 ) // Apply acceleration, deceleration, or freewheeling based on AI decision
    {
        if ( iAIThrottleControl >= 0 )
            FreeWheel( pCar );
        else
            Decelerate( pCar );
    }
    else
    {
        Accelerate( pCar );
    }
}
