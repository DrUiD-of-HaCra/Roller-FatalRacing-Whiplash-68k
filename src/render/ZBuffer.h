#ifndef TRACK5_ZBUFFER_H
#define TRACK5_ZBUFFER_H

enum { Z_FULL, Z_OFF, Z_HYBRID };

// Keep fixed builds available for comparing memory use and generated code.
#if defined( NO_ZBUFFER )
enum { z_mode = Z_OFF };
#elif defined( HYBRID_Z )
enum { z_mode = Z_HYBRID };
#elif defined( DEPTH16 ) || defined( SPAN_STATS ) || defined( MAKE_VISIBILITY )
enum { z_mode = Z_FULL };
#else
#define SWITCHABLE_Z
extern int z_mode;
#endif

#endif
