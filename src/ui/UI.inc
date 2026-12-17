static const int dam_remap[256] = //000A35E4
{
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, 8, 7, 6, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, 5, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, 13, 12, 11, 10, 9,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, -1, -1, -1, -1,
  -1, -1, -1, -1, 4, 3, 2, 1
};
static struct PanelSprite position_art[34], title_font[26], menu_font[36], car_icons[8];
static unsigned char pixels_ui[131072];
extern unsigned char shade_levels[2][256];

// Read one sprite bank into persistent memory after validating its bounds.
static int read_bank( FILE *file, struct PanelSprite *bank, int count, unsigned *used )
{
    for ( int i = 0; i < count; ++i )
    {
        int w = fgetc( file );
        int h = fgetc( file );
        if ( w < 0 || h < 0 || w > 96 || h > 96 || *used + w * h > sizeof( pixels_ui ) )
        {
            return 0;
        }
        unsigned char *data = pixels_ui + *used;
        if ( fread( data, 1, w * h, file ) != w * h )
        {
            return 0;
        }
        bank[i] = (struct PanelSprite){ w, h, data };
        *used += w * h;
    }
    return 1;
}

// Load the locally converted interface and palette lookup tables.
int load_interface( void )
{
    FILE *file = fopen( "interface.bin", "rb" );
    if ( !file )
    {
        return 0;
    }
    unsigned used = 0;
    int ok = fread( shade_levels, 1, 512, file ) == 512 &&
             read_bank( file, position_art, 34, &used ) &&
             read_bank( file, title_font, 26, &used ) &&
             read_bank( file, menu_font, 36, &used ) &&
             read_bank( file, car_icons, 8, &used ) &&
             fgetc( file ) == EOF;
    fclose( file );
    return ok;
}
