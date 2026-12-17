#pragma once
#include <stdint.h>
#include <stdbool.h>

// Only forward declarations are needed for unused desktop interfaces.
typedef uint32_t Uint32;
typedef uint64_t Uint64;
typedef Uint32 SDL_TimerID;
typedef struct SDL_Window SDL_Window;
typedef struct SDL_GPUDevice SDL_GPUDevice;
typedef struct SDL_GPUTexture SDL_GPUTexture;
typedef struct SDL_GPUViewport SDL_GPUViewport;
typedef struct SDL_GPUCommandBuffer SDL_GPUCommandBuffer;
typedef struct SDL_AtomicInt SDL_AtomicInt;
typedef struct SDL_Mutex SDL_Mutex;
typedef union SDL_Event SDL_Event;

// Describe the unused timer callback in the upstream header.
typedef Uint64 (*SDL_NSTimerCallback)( void *, SDL_TimerID, Uint64 );
