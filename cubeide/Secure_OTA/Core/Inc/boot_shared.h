/*
 * boot_shared.h
 *
 *  Created on: 12-Dec-2026
 *      Author: Ansh
 */

#ifndef INC_BOOT_SHARED_H_
#define INC_BOOT_SHARED_H_
#include <stdint.h>


#define BOOT_MAGIC_UPDATE      0xB00710ADU
#define SLOT_A                 0u
#define SLOT_B                 1u


typedef struct{
	uint32_t magic;
	uint32_t magic_inv;
	uint32_t from_slot;
	uint32_t spare[5];
}boot_shared_t;



_Static_assert(sizeof(boot_shared_t) == 32, "boot_shared_t must fill NOINIT exactly");
static uint8_t update_mode =0;
static uint32_t target_slot = SLOT_B;
extern volatile boot_shared_t boot_shared;
#endif /* INC_BOOT_SHARED_H_ */
