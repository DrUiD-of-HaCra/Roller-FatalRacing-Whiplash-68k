// Project a circuit in plan view without changing the race currently on screen.
int track_preview( int id, unsigned char points[][2], short *altitude )
{
    double x[MAX_SECTIONS], z[MAX_SECTIONS];
    double left = 0, right = 0, low = 0, high = 0;
    int size, valid = 1;
    char name[32];
    snprintf( name, sizeof( name ), "track%d.trk", id );
    unsigned char *raw = unpack_file( name, 1048576, &size );
    if ( !raw )
    {
        return 0;
    }
    char *line = strtok( (char *)raw, "\r\n" );
    int count = line ? (int)field( &line, &valid ) : 0;
    if ( count < 36 || count > MAX_SECTIONS )
    {
        free( raw );
        return 0;
    }
    double height[MAX_SECTIONS], dy = 0;
    double dx = 0, dz = 0;
    for ( int i = 0; i < count; ++i )
    {
        line = strtok( NULL, "\r\n" );
        if ( !line )
        {
            valid = 0;
            break;
        }
        for ( int j = 0; j < 6; ++j )
        {
            field( &line, &valid );
        }
        double length = field( &line, &valid );
        double angle = field( &line, &valid ) * 0.01745329252;
        double pitch = field( &line, &valid ) * 0.01745329252;
        double run = length * cos( pitch );
        height[i] = dy;
        dy += length * sin( pitch );
        x[i] = dx;
        z[i] = dz;
        left = fmin( left, dx );
        right = fmax( right, dx );
        low = fmin( low, dz );
        high = fmax( high, dz );
        dx -= run * sin( angle );
        dz += run * cos( angle );
        if ( !valid || !strtok( NULL, "\r\n" ) || !strtok( NULL, "\r\n" ) )
        {
            valid = 0;
            break;
        }
    }
    free( raw );
    double extent = fmax( right-left, high-low );
    if ( !valid || extent <= 0 )
    {
        return 0;
    }
    double scale = 56 / extent;
    double precision = altitude ? 4 : 1;
    for ( int i = 0; i < count; ++i )
    {
        if ( altitude )
        {
            altitude[i] = (short)( height[i] * scale * 8 );
        }
        points[i][0] = (unsigned char)( (30 + (x[i]-(left+right)*0.5) * scale) * precision );
        points[i][1] = (unsigned char)( (30 - (z[i]-(low+high)*0.5) * scale) * precision );
    }
    return count;
}

// Produce a flat map for the HUD.
int track_outline( int id, unsigned char points[][2] )
{
    return track_preview( id, points, NULL );
}
