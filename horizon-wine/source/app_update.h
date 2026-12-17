#pragma once
int corkdeck_check_update( void *unused );
const char *corkdeck_pending_update(void);
void corkdeck_stop_update(void);
int corkdeck_finish_update( int install );
