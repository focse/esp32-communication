#pragma once

#ifndef _UDP_TRANSPORT_H_
#define _UDP_TRANSPORT_H_

#include "common.h"

#define SEND_WITH_ACK  0

#define SEND_RETRY_TIMES  3

extern uint16_t sequenceNumber;

void init_udp();
void send_udp_data(uint8_t *data, uint16_t len);

#endif  //_UDP_TRANSPORT_H_