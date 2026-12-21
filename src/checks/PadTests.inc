// Drive simulated CD32 button edges through SDL and the standard menu dispatcher.
static unsigned pad_sample( int frame )
{
    static const unsigned samples[] = {
        PLAY, 0, PAD_DOWN, 0, PAD_RIGHT, 0, 0, PAD_DOWN, 0, PAD_DOWN,
        PAD_LEFT, 0, RED, 0, RED, RED, RED, RED, RED, RED,
        RED|FORWARD, RED, RED|GREEN, RED, RED|REVERSE_PAD, RED, 0, 0
    };
    return frame < sizeof( samples ) / sizeof( samples[0] ) ? samples[frame] : 0;
}
