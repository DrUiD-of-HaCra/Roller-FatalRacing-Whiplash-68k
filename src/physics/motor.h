#ifndef TRACK5_MOTOR_H
#define TRACK5_MOTOR_H

#define WORD RollerWord
#include "types.h"
#undef WORD
#include "motor_car.h"

struct Motor
{
    tCar car;
    double remainder;
    int steer_key, wheel, turn_rate, yaw_step;
    int surface_index, slip, previous_input;
    float wheel_fraction, bank_force;
};

// Select manual or automatic transmission and optionally shift a forward gear.
void motor_shift( struct Motor *motor, int manual, int direction );

// Set the drivetrain state to a specified road speed in world units per second.
void motor_set_speed( struct Motor *motor, float speed );

// Reflect the car from a wall using the upstream collision response.
void motor_hit_wall( struct Motor *motor, int right, float tangent, float *heading, float *speed );

// Advance the original ROLLER motor at its native 36 Hz.
float motor_advance( struct Motor *motor, float dt, int throttle, int brake,
                     float gravity, float *speed );

// Calculate landing damage for any car on the grid.
float motor_landing_loss( int model, float impact, float elevation );

// Apply landing wear and identify roof contact in the road frame.
void motor_land( struct Motor *motor, float bank, float elevation, float impact );

struct TrafficCar
{
    float distance, lane, forward, sideways, heading, health;
    int clear, spin, section, lap, rank, pit;
    float rotation, altitude;
    double ticks;
};

// Initialize all drivers and reset the ROLLER random sequence.
void reset_drivers( void );

// Run one driver's decisions and return the number of avoidance ticks.
int drive_rival( struct TrafficCar *grid, int driver, float length, float time, float dt );

// Resolve a closing pair using its oriented bounds, velocities and design masses.
int collide_pair( struct TrafficCar *a, struct TrafficCar *b, int first, int second, float gap, int damage_enabled );

#endif
