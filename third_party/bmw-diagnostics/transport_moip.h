#ifndef BD_TRANSPORT_MOIP_H
#define BD_TRANSPORT_MOIP_H
#include "app.h"
/* Real transport: CIC MOIP service, tester F7 (reaches PT-CAN). One session,
 * used only from the worker thread. Clear-DTC is enabled per open. */
void bd_moip_transport(BdTransport *t);
#endif
