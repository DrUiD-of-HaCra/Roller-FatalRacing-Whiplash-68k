#include "motor.h"
#include "Track.h"
#include "engines.h"
#include "motor_store.h"
#include "motor_track.h"
#include "motor_info.h"
#include "motor_surfaces.h"
#include <math.h>
#include <float.h>
#include <stdlib.h>

static int initialized;
static tStoreEngine StoreEngines[14];
static float eng_chg_revs[168];
static const int player1_car = 0, player2_car = -1;
static const int DriveView[2] = { 1, 1 };
static const int race_started = 1;
static int human_control[GRID_SIZE] = { 1 };
static const int cheat_control = 0, textures_off = 0, g_bAINoCheatStart = 0;
#include <string.h>
#include <stdbool.h>
#define TRAK_LEN track_count
static tData localdata[MAX_SECTIONS];
static tTrackInfo TrackInfo[MAX_SECTIONS];
static float tsin[16384], tcos[16384];
static int leftang, rightang;
static const int death_race = 0;

#define SOUND_SAMPLE_GRSHIFT 5

// The selected view suppresses the external gear-change sample in change_gear.
extern void sfxsample( int sample, int volume );

// Apply the drivetrain's redline wear to the player's engine.
static void dodamage( tCar *car, float damage )
{
    car->fHealth = fmaxf( 0, car->fHealth - damage * CarEngines.engines[car->byCarDesignIdx].fDurability );
}

// Calculate landing damage for any car on the grid.
float motor_landing_loss( int model, float impact, float elevation )
{
    return fabsf( impact * sinf( elevation ) * 0.05f ) * CarEngines.engines[model].fDurability;
}

// Use landontrack's inverted bank interval and normal-impact damage.
void motor_land( struct Motor *motor, float bank, float elevation, float impact )
{
    tCar *car = &motor->car;
    // Use the same normalized bank as touchdown so 90 degrees cannot truncate to 4095.
    car->iStunned = fabsf( bank ) >= 1.570796327f ? -1 : 0;
    if ( car->iStunned )
    {
        car->iSteeringInput = 0;
        motor->wheel = 0;
        motor->turn_rate = 0;
    }
    car->fHealth = fmaxf( 0, car->fHealth - motor_landing_loss( car->byCarDesignIdx, impact, elevation ) );
}

#include "motor_source.inc"

// Apply one manual shift through the ROLLER engine curves before the next driving tick.
void motor_shift( struct Motor *motor, int manual, int direction )
{
    human_control[0] = manual ? 2 : 1;
    tCar *car = &motor->car;
    int model = car->byCarDesignIdx;
    int gear = (signed char)car->byGearAyMax;
    int next = gear + direction;
    if ( manual && direction && gear >= 0 && next >= 0 && next < CarEngines.engines[model].iNumGears )
    {
        car->fPower = (float)change_gear( gear, next, car, model );
        car->byGearAyMax = next;
    }
}

// Initialize the engine tables once and synchronize speed after a collision.
void motor_set_speed( struct Motor *motor, float speed )
{
    if ( !initialized )
    {
        for ( int i = 0; i < 16384; ++i )
        {
            double angle = i * (6.28318530718/16384);
            tsin[i] = sin( angle );
            tcos[i] = cos( angle );
        }
        InitCarStructs( );
        localdata[0].fTrackHalfLength = 1;
        localdata[0].fTrackHalfWidth = 1;
        initialized = 1;
    }
    SetEngine( &motor->car, speed / 36.0f );
}

// Convert renderer angles (right positive) to the ROLLER track frame.
void motor_hit_wall( struct Motor *motor, int right, float tangent, float *heading, float *speed )
{
    const float units = 16384 / 6.28318530718f;
    tCar *car = &motor->car;
    car->nYaw = (int)( -*heading * units ) & 16383;
    car->nActualYaw = (car->nYaw+motor->slip) & 16383;
    leftang = rightang = (int)( -tangent * units ) & 16383;
    if ( right )
    {
        hitright( car, 12, 1 );
    }
    else
    {
        hitleft( car, 12, 0 );
    }
    motor->slip = ((car->nActualYaw-car->nYaw+8192) & 16383) - 8192;
    *heading = -(((car->nYaw+8192) & 16383)-8192) / units;
    *speed = car->fFinalSpeed * 36;
}

// Apply ROLLER keyboard centering and the grounded yaw increment for one tick.
static void steering_tick( struct Motor *motor )
{
    const tCarEngine *engine = &CarEngines.engines[motor->car.byCarDesignIdx];
    int limit = engine->iSteeringSensitivity << 8;
    int maximum = engine->iMaxTurnRate << 8;
    int decay = 32 * engine->iTurnDecayRate;
    if ( motor->steer_key )
    {
        if ( motor->turn_rate < 0 )
        {
            motor->turn_rate = abs( motor->wheel ) * (maximum-decay) / limit;
        }
        else
        {
            motor->turn_rate += decay;
        }
        if ( motor->turn_rate > maximum )
        {
            motor->turn_rate = maximum;
        }
        if ( motor->wheel * motor->steer_key <= 0 )
        {
            float response = fminf( 0.55f, fabsf( motor->car.fFinalSpeed ) / 500 );
            motor->wheel = (int)( motor->steer_key * limit * response );
        }
        motor->wheel += motor->steer_key * motor->turn_rate;
        if ( abs( motor->wheel ) > limit )
        {
            motor->wheel = motor->steer_key * limit;
        }
    }
    else
    {
        int step = engine->iWheelCenteringRate << 8;
        motor->turn_rate = -1;
        if ( abs( motor->wheel ) <= step )
        {
            motor->wheel = 0;
        }
        else
        {
            motor->wheel += motor->wheel < 0 ? step : -step;
        }
    }
    motor->wheel_fraction = (float)( motor->wheel ) / limit;
    int input = motor->wheel / 256;
    double speed = fabs( motor->car.fFinalSpeed );
    if ( speed < engine->iSteeringSpeedLimit )
    {
        return;
    }
    if ( speed < 360.0 )
    {
        input = (int)( 6 * input * (360.0-speed) * 0.00027777778 + input );
    }
    // Keep a useful full-lock radius as speed rises, before applying tire grip.
    float requested = motor->wheel_fraction * fminf( 125, speed * (16384/6.28318530718f) / 10000 );
    if ( fabsf( requested ) > abs( input ) )
    {
        input = (int)( requested );
    }
    motor->yaw_step += input + motor->car.iBankingSteerOffset;
    float offset = fmin( speed, 100 ) * motor->bank_force * 0.16666667;
    motor->car.iBankingSteerOffset = (int)( fminf( 16, fmaxf( -16, offset ) ) );
}

// Bring the direction of travel toward body yaw using updatecar2 surface limits.
static void grip_tick( struct Motor *motor, int yaw_change )
{
    const tSurface *road = &surface[motor->surface_index];
    const tCarEngine *engine = &CarEngines.engines[motor->car.byCarDesignIdx];
    float health = fminf( 1, (motor->car.fHealth+34) * 0.01f );
    float divisor = 2.5f - health * 1.5f;
    float cap = engine->fMaxGripLimit;
    float primary = fmaxf( 0, fminf( cap, (road->iGripModifier+engine->fGripBonus) / divisor ) );
    float secondary = fmaxf( 0, fminf( cap * 0.5f, (road->iSecondaryGrip+engine->fGripBonus) / divisor ) );
    float speed = fabsf( motor->car.fFinalSpeed );
    float limit = health * 200;
    if ( speed <= road->fBaseGrip )
    {
        limit += (primary-limit) * speed / road->fBaseGrip;
    }
    else
    {
        float end = road->fGripMultiplier * health;
        limit = primary + (secondary-primary) * (speed-road->fBaseGrip) / (end-road->fBaseGrip);
    }
    // Scale grip with the surface so loose shoulders still allow sliding.
    float cornering = fminf( primary, speed * (16384/6.28318530718f) / 10500 );
    limit = fmaxf( limit, cornering * health );
    int difference = ((motor->slip+yaw_change+8192) & 16383) - 8192;
    limit *= 1 + 4 * sinf( abs( difference ) * (6.28318530718f/16384) );
    int correction = (int)( fmaxf( -limit, fminf( limit, difference ) ) );
    motor->slip = difference - correction;
    int input = motor->wheel / 256;
    if ( !input || abs( input ) > abs( motor->previous_input ) )
    {
        int align = (int)( fmaxf( -limit, fminf( limit, motor->slip ) ) );
        motor->slip -= align;
        motor->yaw_step -= align;
    }
    motor->previous_input = input;
}

// Integrate distance between native ticks, carrying fractional time across frames.
float motor_advance( struct Motor *motor, float dt, int throttle, int brake,
                     float gravity, float *speed )
{
    tCar *car = &motor->car;
    motor->yaw_step = 0;
    double remaining = dt * 36.0;
    float distance = 0;
    float old_gravity = localdata[0].gravity.fX;
    localdata[0].gravity.fX = gravity;
    while ( remaining > 0 )
    {
        double step = fmin( remaining, 1.0 - motor->remainder );
        distance += step * car->fFinalSpeed;
        motor->remainder += step;
        remaining -= step;
        if ( motor->remainder >= 1.0 )
        {
            motor->remainder = 0;
            car->byThrottlePressed = throttle;
            if ( brake )
            {
                Decelerate( car );
            }
            else if ( throttle )
            {
                Accelerate( car );
            }
            else
            {
                FreeWheel( car );
            }
            float delta = car->fBaseSpeed + car->fSpeedOverflow - car->fFinalSpeed;
            car->fFinalSpeed += fminf( 2, fmaxf( -6, delta ) );
            if ( fabsf( car->fFinalSpeed ) < 0.1f )
            {
                car->fFinalSpeed = 0;
            }
            if ( car->byCollisionTimer )
            {
                --car->byCollisionTimer;
            }
            int previous = motor->yaw_step;
            steering_tick( motor );
            int spin = car->iJumpMomentum;
            motor->yaw_step += spin;
            car->iJumpMomentum -= abs( spin ) <= 50 ? spin : (spin > 0 ? 50 : -50);
            grip_tick( motor, motor->yaw_step - previous );
        }
    }
    localdata[0].gravity.fX = old_gravity;
    *speed = car->fFinalSpeed * 36;
    return distance;
}

static tCar Car[GRID_SIZE];
enum { TRAK_COLOUR_CENTER = 1 };
static const int readsample, writesample, lastsample;
static int TrakColour[MAX_SECTIONS][3];
static unsigned g_uiRandState;
static unsigned long long g_ullRandDraws;
static const int winner_mode, player_type, cheat_mode, champ_mode, champ_go[GRID_SIZE], finished_car[GRID_SIZE];
int numcars = 5, selected_model;
static const int NoOfLaps = 3;
static int stops[MAX_SECTIONS], numstops;

// Update the four active opponents on each native decision tick.
static const int nearcall[4][4] = {
    { 1, 2, 3, 4 }, { 5, 6, 7, 8 }, { 9, 10, 11, 12 }, { 13, 14, 15, 0 }
};
static int nearcarcheck;
static unsigned decisions[GRID_SIZE];
static float snapshot_time;

// Check the intervening surfaces before selecting a nearby car.
bool linevalid( int chunk, float start, float end );

// Select the cars ahead and behind and project the next racing line.
void findnearcars( tCar *car, int *left, float *lt, int *right, float *rt, float *x, float *y );

#include "traffic.inc"
#include "Near.inc"

// Initialize the track frame and the persistent state of the selected grid.
void reset_drivers( void )
{
    memset( Car, 0, sizeof( Car ) );
    memset( decisions, 0, sizeof( decisions ) );
    snapshot_time = -1;
    numstops = 0;
    for ( int i = 0; i < TRAK_LEN; ++i )
    {
        if ( lines[i].flags & SURFACE_FLAG_PIT_BOX )
        {
            stops[numstops++] = i;
        }
    }
    g_uiRandState = 12345;
    g_ullRandDraws = 0;
    for ( int i = 0; i < TRAK_LEN; ++i )
    {
        tData *data = &localdata[i];
        data->fTrackHalfWidth = lines[i].width;
        data->fTrackHalfLength = lines[i].length * 0.5f;
        data->fAIMaxSpeed = lines[i].speed;
        data->fAILine1 = -lines[i].lane[0];
        data->fAILine2 = -lines[i].lane[1];
        data->fAILine3 = -lines[i].lane[2];
        data->fAILine4 = -lines[i].lane[3];
        for ( int axis = 0; axis < 3; ++axis )
        {
            data->pointAy[axis].fX = lines[i].forward[axis];
            data->pointAy[axis].fY = lines[i].lateral[axis];
        }
        data->pointAy[3].fX = -lines[i].center[0];
        data->pointAy[3].fY = -lines[i].center[1];
        data->pointAy[3].fZ = -lines[i].center[2];
        TrackInfo[i].fLShoulderWidth = lines[i].shoulder[0];
        TrackInfo[i].fRShoulderWidth = lines[i].shoulder[1];
        TrakColour[i][0] = lines[i].left;
        TrakColour[i][2] = lines[i].right;
        TrakColour[i][1] = numstops ? lines[i].flags : lines[i].flags & ~SURFACE_FLAG_PIT_ZONE;
    }
    for ( int i = 0; i < numcars; ++i )
    {
        tCar *car = &Car[i];
        car->iDriverIdx = i;
        car->byCarDesignIdx = model_for( i );
        car->iLaneType = 1;
        car->fCarHalfWidth = CarBaseY;
        car->iAICurrentLine = i ? 1 + (i-1) % 3 : 0;
        car->iAITargetLine = -1;
        car->iAITargetCar = -1;
        car->iTrackedCarIdx = -1;
        car->byThrottlePressed = 1;
        car->fHealth = 100;
        SetEngine( car, 0 );
    }
}

// Apply the original 36 Hz throttle and steering decisions in road coordinates.
int drive_rival( struct TrafficCar *grid, int driver, float length, float time, float dt )
{
    struct TrafficCar *body = &grid[driver];
    tCar *car = &Car[driver];
    int avoiding = 0;
    body->ticks += dt * 36.0;
    while ( body->ticks >= 1 )
    {
        body->ticks -= 1;
        if ( snapshot_time != time )
        {
            snapshot_time = time;
            for ( int i = 0; i < numcars; ++i )
            {
                int section = grid[i].section;
                // Refresh the AI frame when an animated road section has moved.
                tData *surface = &localdata[section];
                surface->gravity.fX = course[section].gravity;
                for ( int axis = 0; axis < 3; ++axis )
                {
                    surface->pointAy[axis].fX = lines[section].forward[axis];
                }
                surface->pointAy[3].fX = -lines[section].center[0];
                surface->pointAy[3].fY = -lines[section].center[1];
                surface->pointAy[3].fZ = -lines[section].center[2];
                Car[i].byLives = grid[i].health > 0;
                Car[i].iControlType = grid[i].clear ? 0 : 3;
                Car[i].pos.fX = grid[i].distance - course[section].distance - localdata[section].fTrackHalfLength;
                Car[i].pos.fY = -grid[i].lane;
                Car[i].nCurrChunk = grid[i].section;
                Car[i].byLapNumber = grid[i].lap;
                Car[i].byRacePosition = grid[i].rank;
                Car[i].fHealth = grid[i].health;
                Car[i].nYaw = (int)( -grid[i].heading * (16384/6.28318530718f) ) & 16383;
                Car[i].nActualYaw = Car[i].nYaw;
                if ( !i )
                {
                    Car[i].fFinalSpeed = grid[i].forward / 36;
                }
            }
        }
        if ( fabsf( car->fFinalSpeed * 36 - body->forward ) > 0.1f )
        {
            SetEngine( car, fmaxf( 0, body->forward / 36 ) );
        }
        float width = lines[body->section].width;
        car->iLaneType = body->lane < -width ? 0 : body->lane > width ? 2 : 1;
        int strip = TrakColour[body->section][car->iLaneType] & SURFACE_FLAG_PIT;
        if ( strip && body->forward < 36 && car->fHealth < 100 )
        {
            car->fHealth = fminf( 100, car->fHealth + 0.5f );
            body->health = car->fHealth;
            body->forward = 0;
            body->sideways = 0;
            body->pit = 1;
            car->byDebugDamage = car->fHealth < 100;
            car->iSteeringInput = 0;
            SetEngine( car, 0 );
            continue;
        }
        car->byDebugDamage = 0;
        car->fTotalRaceTime = time;
        car->iAIUpdateTimer = 0;
        unsigned tick = decisions[driver]++;
        nearcarcheck = tick ? (int)( tick % ((numcars+2)/4) ) : (driver-1) / 4;
        autocar2( car );
        body->pit = car->iAITargetCar >= 0 && car->fHealth < 100;
        avoiding += car->iTrackedCarIdx >= 0;
        float delta = car->fBaseSpeed + car->fSpeedOverflow - car->fFinalSpeed;
        car->fFinalSpeed += fminf( 2, fmaxf( -6, delta ) );
        body->forward = fmaxf( 0, car->fFinalSpeed * 36 );
        body->health = car->fHealth;
        body->rotation += body->spin * (6.28318530718f/16384);
        body->spin -= abs( body->spin ) <= 50 ? body->spin : (body->spin > 0 ? 50 : -50);
        body->rotation *= 0.92f;
    }
    float turn = -car->iSteeringInput * 4.0f;
    body->sideways += fminf( 1, dt * 6 ) * (fmaxf( -2500, fminf( 2500, turn ) )-body->sideways);
    return avoiding;
}

// Measure obliqueness relative to the impact axis, independent of pair ordering.
static int impact_spin( const struct TrafficCar *car, float x, float y, float scale )
{
    float cross = car->sideways * x - car->forward * y;
    float dot = car->forward * x + car->sideways * y;
    if ( cross == 0 )
    {
        return 0;
    }
    float angle = atan2f( dot < 0 ? -cross : cross, fabsf( dot ) );
    return (int)( fmaxf( -1300, fminf( 1300, angle * (16384/6.28318530718f) * scale ) ) );
}

// Exchange normal momentum and divide impact wear as in testcoll.
int collide_pair( struct TrafficCar *a, struct TrafficCar *b, int first, int second, float gap, int damage_enabled )
{
    float side = b->lane - a->lane;
    if ( a->clear != b->clear || (a->clear && fabsf( a->altitude - b->altitude ) > 400) ||
         fabsf( gap ) > 2400 || fabsf( side ) > 2400 )
    {
        return 0;
    }
    float units = 16384 / 6.28318530718f;
    if ( !checkintersect( 0, 0, a->heading * units, gap, side, b->heading * units, CarBaseX, CarBaseY ) )
    {
        return 0;
    }
    float distance = sqrtf( gap * gap + side * side );
    float x = distance > 0 ? gap / distance : 1;
    float y = distance > 0 ? side / distance : 0;
    float first_speed = a->forward * x + a->sideways * y;
    float second_speed = b->forward * x + b->sideways * y;
    float closing = first_speed - second_speed;
    if ( closing <= 0 )
    {
        return 0;
    }
    const tCarEngine *one = &CarEngines.engines[model_for( first )];
    const tCarEngine *two = &CarEngines.engines[model_for( second )];
    if ( damage_enabled )
    {
        float scale = 2 * closing / (36 * 2048 * (one->fMass+two->fMass));
        a->spin = impact_spin( b, x, y, scale * two->fMass );
        b->spin = impact_spin( a, x, y, scale * one->fMass );
    }
    float impulse = 1.6f * closing / (one->fMass+two->fMass);
    a->forward -= impulse * two->fMass * x;
    a->sideways -= impulse * two->fMass * y;
    b->forward += impulse * one->fMass * x;
    b->sideways += impulse * one->fMass * y;
    if ( !damage_enabled )
    {
        return 1;
    }
    float weight_a = fmaxf( 0.01f, -second_speed / 36 );
    float weight_b = fmaxf( 0.01f, first_speed / 36 );
    weight_a = fminf( weight_a, 9 * weight_b );
    weight_b = fminf( weight_b, 9 * weight_a );
    float damage = (closing/36+1) * 0.006f / (weight_a+weight_b);
    a->health = fmaxf( 0, a->health - damage * weight_a * one->fDurability );
    b->health = fmaxf( 0, b->health - damage * weight_b * two->fDurability );
    return 1;
}
