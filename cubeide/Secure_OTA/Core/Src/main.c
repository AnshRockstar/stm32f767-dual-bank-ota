/* USER CODE BEGIN Header */
/**
 ******************************************************************************
 * @file           : main.c
 * @brief          : Main program body
 ******************************************************************************
 * @attention
 *
 * Copyright (c) 2026 STMicroelectronics.
 * All rights reserved.
 *
 * This software is licensed under terms that can be found in the LICENSE file
 * in the root directory of this software component.
 * If no LICENSE file comes with this software, it is provided AS-IS.
 *
 ******************************************************************************
 */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include <stdio.h>
#include <string.h>
#include "boot_shared.h"
#include "image_header.h"
#include "sha256.h"
#include "uECC.h"
#include "pubkey.h"
#include "aes.h"
#include "aes_key.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define SIG_OK  0x5A5A3C3Cu        /* unusual value: hard to hit by a glitch */
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

UART_HandleTypeDef huart3;

/* USER CODE BEGIN PV */
static uint8_t  update_mode = 0;
static uint32_t target_slot = SLOT_A;
__attribute__((section(".noinit")))  volatile boot_shared_t boot_shared;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MPU_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART3_UART_Init(void);
/* USER CODE BEGIN PFP */
static uint32_t image_sig_check(uint32_t base);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
extern uint32_t __slot_a_start[];
extern uint32_t __slot_b_start[];
extern uint32_t __slot_size[];
typedef void (*pFunction)(void);

static void bl_print(const char *s) {
	HAL_UART_Transmit(&huart3, (uint8_t*) s, strlen(s), 1000);
}

static void bl_print_u32(uint32_t v)
{
	char b[11];
	int i=10;
	b[i]=0;
	do
	{
		b[--i]='0'+(v%10);
		v/=10;
	}while(v);
	bl_print(&b[i]);
}

static void jump_to_app(uint32_t app_addr) {
	uint32_t app_sp = *(volatile uint32_t*) (app_addr + 0u);
	uint32_t app_reset = *(volatile uint32_t*) (app_addr + 4u);
	uint32_t size = (uint32_t) __slot_size;
	/* Sanity checks: is there a real app here? */
	if (app_sp < 0x20000000U || app_sp > 0x20080000U)
		return; /* SP must be in RAM   */
	if (app_reset < app_addr || app_reset >= app_addr + size)
		return; /* reset inside slot  */

	/* Undo everything the bootloader set up */
	__disable_irq();
	SysTick->CTRL = 0;
	SysTick->LOAD = 0;
	SysTick->VAL = 0;
	HAL_UART_DeInit(&huart3);
	HAL_RCC_DeInit(); /* back to HSI 16 MHz, PLL off */
	HAL_DeInit(); /* reset all peripherals */
	HAL_MPU_Disable();
	for (uint32_t i = 0; i < 8; i++) {
		NVIC->ICER[i] = 0xFFFFFFFFU; /* disable every IRQ */
		NVIC->ICPR[i] = 0xFFFFFFFFU; /* clear every pending IRQ */
	}

	SCB->VTOR = app_addr; /* belt and braces; the app sets it again */
	__set_MSP(app_sp); /* load the app's stack */
	__DSB();
	__ISB();
	__enable_irq(); /* app expects interrupts ON, like after reset */
	((pFunction) app_reset)(); /* go! never returns */
}


/* CRC32, same algorithm as Python's zlib.crc32 */
static uint32_t crc32_sw(const uint8_t *p, uint32_t len)
{
  uint32_t crc = 0xFFFFFFFFU;
  while (len--)
  {
    crc ^= *p++;
    for (int k = 0; k < 8; k++)
      crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
  }
  return ~crc;
}



static int image_valid(uint32_t base)
{
	const image_header_t *h =(const image_header_t *)base;
	uint32_t app = base+IMG_HDR_SIZE;
	uint32_t reset = *(volatile uint32_t *)(app+4u);

	if(h->magic!=IMG_MAGIC) return 0;
	if(h->size == 0 || h->size > (uint32_t)__slot_size-IMG_HDR_SIZE) return 0;

	if(reset< app ||reset>= base+(uint32_t)__slot_size) return 0;
	if(crc32_sw((const uint8_t *)app, h->size)!=h->crc32) return 0;
	if (image_sig_check(base) != SIG_OK) return 0;
	if (image_sig_check(base) != SIG_OK) return 0;   /* 2nd time: glitch hardening */
	return 1;
	return 1;
}

/* hash exactly what ota.py signs: magic|version|size | sec_version | app */
static void image_hash(uint32_t base, uint8_t out[32])
{
    const image_header_t *h = (const image_header_t *)base;
    sha256_ctx c;
    sha256_init(&c);
    sha256_update(&c, (const uint8_t *)base, 12);                 /* magic,version,size */
    sha256_update(&c, (const uint8_t *)&h->sec_version, 4);       /* 0x68 */
    sha256_update(&c, (const uint8_t *)(base + IMG_HDR_SIZE), h->size);  /* app */
    sha256_final(&c, out);
}




static uint32_t image_sig_check(uint32_t base)
{
    const image_header_t *h = (const image_header_t *)base;
    uint8_t hsh[32];
    image_hash(base, hsh);
    if (!uECC_verify(PUBKEY, hsh, 32, h->signature, uECC_secp256r1()))
        return 0;
    return SIG_OK;
}
static void bl_print_hex(const uint8_t *p, uint32_t n)
{
    static const char hx[] = "0123456789abcdef";
    char s[3] = {0};
    while (n--) { s[0] = hx[*p >> 4]; s[1] = hx[*p++ & 15]; bl_print(s); }
}

#define SLOT_A_FIRST_SECTOR     FLASH_SECTOR_5
#define SLOT_B_FIRST_SECTOR     FLASH_SECTOR_17
#define SLOT_NUM_SECTORS         7u

static uint32_t slot_addr(uint32_t slot)
{
  return (slot == SLOT_A) ? (uint32_t)__slot_a_start : (uint32_t)__slot_b_start;
}

static HAL_StatusTypeDef slot_erase(uint32_t slot)
{
	FLASH_EraseInitTypeDef e={0};
	uint32_t bad_sector = 0;
	e.TypeErase = FLASH_TYPEERASE_SECTORS;
	e.Sector    = (slot == SLOT_A) ? SLOT_A_FIRST_SECTOR : SLOT_B_FIRST_SECTOR;
	e.NbSectors = SLOT_NUM_SECTORS;
	e.VoltageRange = FLASH_VOLTAGE_RANGE_3;

	HAL_FLASH_Unlock();
	__HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_ALL_ERRORS);   /* drop stale errors */

	HAL_StatusTypeDef st = HAL_FLASHEx_Erase(&e, &bad_sector);
	HAL_FLASH_Lock();

	return st;

}

static HAL_StatusTypeDef flash_write(uint32_t addr, const uint8_t *data,uint32_t len)
{
	HAL_StatusTypeDef st = HAL_OK;

	HAL_FLASH_Unlock();
	__HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_ALL_ERRORS);   /* drop stale errors */
	  for (uint32_t i = 0; i < len && st == HAL_OK; i += 4)
	  {
	    uint32_t word = 0xFFFFFFFFU;                         /* pad the last bytes with erased value */
	    memcpy(&word, &data[i], (len - i >= 4) ? 4 : (len - i));
	    st = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr + i, word);
	    if (st == HAL_OK && *(volatile uint32_t *)(addr + i) != word)
	      st = HAL_ERROR;                                    /* read-back verify */
	  }
	  HAL_FLASH_Lock();
	  return st;
}
/* Write one header flag word (FF -> 0). base = slot start address. */
static int write_flag(uint32_t base, volatile uint32_t *flag)
{
    if (*flag != FLAG_UNSET) return 0;      /* already written: never rewrite */

    uint32_t addr = (uint32_t)flag;
    if (addr < base || addr >= base + IMG_HDR_SIZE) return -1; /* stay in header */

    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_ALL_ERRORS);
    HAL_StatusTypeDef st = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr, FLAG_SET);
    HAL_FLASH_Lock();

    return (st == HAL_OK && *flag == FLAG_SET) ? 0 : -1;  /* read back */
}


static int write_word_once(volatile uint32_t *w, uint32_t val)
{
	if(*w != FLAG_UNSET) return -1;
	HAL_FLASH_Unlock();
	HAL_StatusTypeDef st = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD,(uint32_t)w,val);
	HAL_FLASH_Lock();
	return(st == HAL_OK && *w ==val)? 0:1;
}

/* ---- M4: anti-rollback counter in sector 4 ---- */
#define SECCNT_BASE   0x08010000u          /* sector 4, 64 KB */
#define SECCNT_WORDS  16384u               /* 64 KB / 4 */

static uint32_t sec_min_read(void)
{
    volatile uint32_t *w = (volatile uint32_t *)SECCNT_BASE;
    uint32_t n = 0;
    while (n < SECCNT_WORDS && w[n] != FLAG_UNSET) n++;   /* count used words */
    return n;
}

static void sec_min_raise(uint32_t target)
{
    volatile uint32_t *w = (volatile uint32_t *)SECCNT_BASE;
    if (target > SECCNT_WORDS) return;      /* nonsense value: do nothing */
    uint32_t n = sec_min_read();
    if (n >= target) return;                /* already high enough */

    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_ALL_ERRORS);
    while (n < target) {
        if (HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, (uint32_t)&w[n], 0) != HAL_OK) break;
        n++;
    }
    HAL_FLASH_Lock();
}

#define SLOT_NONE  (-1)

static int slot_usable(int slot)
{
    uint32_t base = slot_addr(slot);
    volatile image_header_t *h = (volatile image_header_t *)base;
    if (!image_valid(base))    return 0;
    if (FLAG_IS_USED(h->bad))  return 0;
    if (h->sec_version < sec_min_read()) return 0;   /* M4: too old, rollback */
    return 1;
}

static int pick_slot(void)
{
    int a = slot_usable(SLOT_A), b = slot_usable(SLOT_B);
    if (!a && !b) return SLOT_NONE;
    if (a && !b)  return SLOT_A;
    if (b && !a)  return SLOT_B;

    volatile image_header_t *ha = (volatile image_header_t *)slot_addr(SLOT_A);
    volatile image_header_t *hb = (volatile image_header_t *)slot_addr(SLOT_B);
    if (SEQ_OF(ha) > SEQ_OF(hb)) return SLOT_A;
    if (SEQ_OF(hb) > SEQ_OF(ha)) return SLOT_B;
    if (FLAG_IS_CONFIRMED(hb->confirmed) && !FLAG_IS_CONFIRMED(ha->confirmed)) return SLOT_B;
    return SLOT_A;                                   /* tie -> A */
}

static void iwdg_start(void)                         /* ~8 s, LSI 32 kHz */
{
    IWDG->KR  = 0xCCCC;                              /* start (cannot be stopped) */
    IWDG->KR  = 0x5555;                              /* unlock PR/RLR */
    IWDG->PR  = 6;                                   /* /256 -> 125 Hz */
    IWDG->RLR = 1000;                                /* 1000/125 = 8 s */
    while (IWDG->SR) { }                             /* wait for update */
    IWDG->KR  = 0xAAAA;                              /* reload */
}

static void boot_decide(void)                        /* returns only if nothing bootable */
{

    for (int pass = 0; pass < 2; pass++) {
        int s = pick_slot();
        if (s == SLOT_NONE) return;

        uint32_t base = slot_addr(s);
        volatile image_header_t *h = (volatile image_header_t *)base;
        const char *name = (s == SLOT_A) ? "A" : "B";
        if (FLAG_IS_CONFIRMED(h->confirmed)) {
        	bl_print("boot slot "); bl_print(name); bl_print(" v");
        	bl_print_u32(h->version); bl_print(" (confirmed)\r\n");
            sec_min_raise(h->sec_version);
            bl_print("min_sec = "); bl_print_u32(sec_min_read()); bl_print("\r\n");
            jump_to_app(base + IMG_HDR_SIZE);
        }

        for (int i = 0; i < 3; i++) {
            if (!FLAG_IS_USED(h->trial[i])) {
                write_flag(base, &h->trial[i]);
                bl_print("boot slot "); bl_print(name); bl_print(" v");
                bl_print_u32(h->version); bl_print(" TRIAL ");
                bl_print_u32(i + 1); bl_print("/3\r\n");
                iwdg_start();
                jump_to_app(base + IMG_HDR_SIZE);
            }
        }
        bl_print("slot "); bl_print(name); bl_print(" v");
        bl_print_u32(h->version); bl_print(" failed 3 trials -> BAD\r\n");
        write_flag(base, &h->bad);                    /* then loop picks the other slot */
    }
}


#define ACK        0x79U
#define NACK       0x1FU
#define CHUNK_MAX  256U

/* ---- interrupt-driven RX ring buffer ---- */
#define RB_SIZE 1024U
static volatile uint8_t  rb[RB_SIZE];
static volatile uint16_t rb_head = 0, rb_tail = 0;   /* ISR writes head, main reads tail */
static uint8_t rx_it_byte;

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART3)
  {
    uint16_t next = (rb_head + 1U) % RB_SIZE;
    if (next != rb_tail) { rb[rb_head] = rx_it_byte; rb_head = next; }  /* drop if full */
    HAL_UART_Receive_IT(&huart3, &rx_it_byte, 1);                        /* re-arm at once */
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if (huart->Instance == USART3) HAL_UART_Receive_IT(&huart3, &rx_it_byte, 1);
}

static int uart_read(uint8_t *buf, uint16_t len, uint32_t timeout)
{
  uint32_t t0 = HAL_GetTick();
  uint16_t i = 0;
  while (i < len)
  {
    if (rb_tail != rb_head)                       /* a byte is waiting */
    {
      buf[i++] = rb[rb_tail];
      rb_tail = (rb_tail + 1U) % RB_SIZE;
    }
    else if (timeout != HAL_MAX_DELAY && (HAL_GetTick() - t0) > timeout)
    {
      return 0;                                   /* not enough bytes in time */
    }
  }
  return 1;
}

static void uart_send_byte(uint8_t b)
{
  HAL_UART_Transmit(&huart3, &b, 1, 100);
}


static volatile uint32_t uart_err = 0;     /* count UART errors for diagnosis */

static void rx_flush(void)                 /* after a bad packet: let the line go quiet, drop leftovers */
{
  HAL_Delay(50);
  rb_tail = rb_head;
}
/* M5: decrypt one 'D' packet in RAM (AES-128-CTR). Header (first 0x200) is plain. */
static void ctr_decrypt(uint32_t base, uint32_t off, uint8_t *buf, uint16_t len)
{
    if (off < IMG_HDR_SIZE) return;                     /* header is not encrypted */

    const image_header_t *h = (const image_header_t *)base; /* header already in flash */
    uint8_t iv[16];
    memcpy(iv, h->nonce, 16);

    /* counter = nonce + block number (16-byte big-endian add, like the PC) */
    uint32_t blk = (off - IMG_HDR_SIZE) / 16;
    for (int i = 15; i >= 0 && blk; i--) {
        uint32_t s = iv[i] + (blk & 0xFF);
        iv[i] = (uint8_t)s;
        blk   = (blk >> 8) + (s >> 8);                  /* carry to next byte */
    }

    struct AES_ctx ctx;
    AES_init_ctx_iv(&ctx, AES_KEY, iv);
    AES_CTR_xcrypt_buffer(&ctx, buf, len);              /* cipher ^ stream = plain */
    memset(&ctx, 0, sizeof ctx);                        /* wipe key copy from RAM */
}
static void ota_receive(uint32_t slot)
{
uint8_t cmd,hdr[5], buf[CHUNK_MAX+1];
uint32_t base = slot_addr(slot);
uint32_t size=0,written=0;
uint8_t s_flags = 0;

__HAL_UART_CLEAR_OREFLAG(&huart3);

for(;;)
{
	if(!uart_read(&cmd,1,HAL_MAX_DELAY)) continue;

	if(cmd =='S')
	{
		if(!uart_read(hdr, 5, 1000))
		{
			uart_send_byte(NACK);
			continue;
		}
		size = hdr[0] | (hdr[1]<<8) | (hdr[2]<<16)|(hdr[3]<<24);
		s_flags= hdr[4];
		written =0;
	      if (size == 0 || size > (uint32_t)__slot_size || slot_erase(slot) != HAL_OK)
	      { uart_send_byte(NACK); continue; }
	      uart_send_byte(ACK);
	}
    else if (cmd == 'D')                        /* 'D' + offset(4) + len(2) + data + xor */
    {
      uint8_t h[6];
      if (!uart_read(h, 6, 1000)) { rx_flush(); uart_send_byte(NACK); continue; }
      uint32_t off = h[0] | (h[1] << 8) | (h[2] << 16) | ((uint32_t)h[3] << 24);
      uint16_t len = h[4] | (h[5] << 8);

      if (len == 0 || len > CHUNK_MAX || off + len > size || !uart_read(buf, len + 1, 1000))
      { rx_flush(); uart_send_byte(NACK); continue; }

      uint8_t x = 0;
      for (uint16_t i = 0; i < len; i++) x ^= buf[i];
      if (x != buf[len]) { rx_flush(); uart_send_byte(NACK); continue; }

      if (off + len == written) { uart_send_byte(ACK); continue; }  /* resend of last packet: already written */

      if (off != written) { rx_flush(); uart_send_byte(NACK); continue; }
      ctr_decrypt(base, off, buf, len);                       /* M5 */
      if (flash_write(base + off, buf, len) != HAL_OK)
      { rx_flush(); uart_send_byte(NACK); continue; }

      written += len;
      uart_send_byte(ACK);
    }
    else if (cmd == 'E')
    {
      if (written != size || !image_valid(base))
      { uart_send_byte(NACK); continue; }      /* incomplete, corrupt or wrong slot */
      volatile image_header_t *hc = (volatile image_header_t *)base;
      if (hc->confirmed != FLAG_UNSET || hc->trial[0] != FLAG_UNSET ||
          hc->trial[1] != FLAG_UNSET  || hc->trial[2] != FLAG_UNSET ||
          hc->bad != FLAG_UNSET       || hc->seq != FLAG_UNSET)
      {
        write_flag(base, &hc->bad);            /* never boot this one */
        uart_send_byte(NACK);
        bl_print("\r\nBL: REJECT preset flags\r\n");
        continue;
      }
      if (hc->sec_version < sec_min_read())
      {
        write_flag(base, &hc->bad);
        uart_send_byte(NACK);
        bl_print("\r\nBL: REJECT sec_version too old (rollback)\r\n");
        continue;
      }
      uint32_t other =(slot ==SLOT_A)? SLOT_B:SLOT_A;
      volatile image_header_t *hn = (volatile image_header_t *)base;
      volatile image_header_t *ho = (volatile image_header_t *)slot_addr(other);
      int other_ok = slot_usable(other);
      if(other_ok && hn->version < ho->version && !(s_flags& 1))
      {
    	  write_flag(base, &hn->bad);
    	   uart_send_byte(NACK);
    	   bl_print("\r\nBL: REJECT lower version (use --downgrade)\r\n");
    	   continue;
      }
      write_word_once(&hn->seq, (other_ok ? SEQ_OF(ho) : 0u) + 1u);
      uart_send_byte(ACK);
      bl_print("\r\nBL: image written + CRC OK, jumping\r\n");
      HAL_Delay(50);          /* let the ACK/text go out */
      NVIC_SystemReset();     /* new image goes through boot_decide -> TRIAL */
    }
    else if (cmd == 'U')                    /* PC asks again: repeat the prompt */
    {
      bl_print(slot == SLOT_A ? "BL: update mode, target = slot A\r\n"
                              : "BL: update mode, target = slot B\r\n");
      bl_print("READY\r\n");
    }
	    /* any other byte is ignored */
	  }
}




/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MPU Configuration--------------------------------------------------------*/
  MPU_Config();

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_USART3_UART_Init();
  /* USER CODE BEGIN 2 */
	bl_print("\r\n BL: start \r\n");

	if (boot_shared.magic == BOOT_MAGIC_UPDATE
			&& boot_shared.magic_inv == (uint32_t) ~BOOT_MAGIC_UPDATE) {
		update_mode =1;
		target_slot = (boot_shared.from_slot == SLOT_A) ? SLOT_B : SLOT_A;
	}
	  boot_shared.magic     = 0;
	  boot_shared.magic_inv = 0;

	  /* 3. Normal boot: try A, then B. jump_to_app() only returns if the slot is empty/invalid */
	  if (!update_mode)
	  {
	    bl_print("BL: normal boot\r\n");
	    HAL_Delay(20);
	    boot_decide();
	    bl_print("BL: no valid app in any slot\r\n");
	    update_mode = 1;          /* nothing to run, so wait for an image */
	    target_slot = SLOT_A;
	  }

	  /* 4. Update mode */
	  bl_print(target_slot == SLOT_A ? "BL: update mode, target = slot A\r\n"
	                                 : "BL: update mode, target = slot B\r\n");
	  HAL_UART_Receive_IT(&huart3, &rx_it_byte, 1);
	  bl_print("READY\r\n");
	  ota_receive(target_slot);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
	while (1) {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
		HAL_GPIO_TogglePin(LD3_GPIO_Port, LD3_Pin); /* red = stuck in bootloader */
		HAL_Delay(500);
	}
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure LSE Drive Capability
  */
  HAL_PWR_EnableBkUpAccess();

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE3);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_BYPASS;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 4;
  RCC_OscInitStruct.PLL.PLLN = 96;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  RCC_OscInitStruct.PLL.PLLR = 2;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Activate the Over-Drive mode
  */
  if (HAL_PWREx_EnableOverDrive() != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_3) != HAL_OK)
  {
    Error_Handler();
  }
}

/**
  * @brief USART3 Initialization Function
  * @param None
  * @retval None
  */
static void MX_USART3_UART_Init(void)
{

  /* USER CODE BEGIN USART3_Init 0 */

  /* USER CODE END USART3_Init 0 */

  /* USER CODE BEGIN USART3_Init 1 */

  /* USER CODE END USART3_Init 1 */
  huart3.Instance = USART3;
  huart3.Init.BaudRate = 115200;
  huart3.Init.WordLength = UART_WORDLENGTH_8B;
  huart3.Init.StopBits = UART_STOPBITS_1;
  huart3.Init.Parity = UART_PARITY_NONE;
  huart3.Init.Mode = UART_MODE_TX_RX;
  huart3.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart3.Init.OverSampling = UART_OVERSAMPLING_16;
  huart3.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart3.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart3) != HAL_OK)
  {
    Error_Handler();
  }
  /* USER CODE BEGIN USART3_Init 2 */

  /* USER CODE END USART3_Init 2 */

}

/**
  * @brief GPIO Initialization Function
  * @param None
  * @retval None
  */
static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};
  /* USER CODE BEGIN MX_GPIO_Init_1 */

  /* USER CODE END MX_GPIO_Init_1 */

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOB, LD1_Pin|LD3_Pin|LD2_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin : USER_Btn_Pin */
  GPIO_InitStruct.Pin = USER_Btn_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(USER_Btn_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : LD1_Pin LD3_Pin LD2_Pin */
  GPIO_InitStruct.Pin = LD1_Pin|LD3_Pin|LD2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /* USER CODE BEGIN MX_GPIO_Init_2 */

  /* USER CODE END MX_GPIO_Init_2 */
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

 /* MPU Configuration */

void MPU_Config(void)
{
  MPU_Region_InitTypeDef MPU_InitStruct = {0};

  /* Disables the MPU */
  HAL_MPU_Disable();

  /** Initializes and configures the Region and the memory to be protected
  */
  MPU_InitStruct.Enable = MPU_REGION_ENABLE;
  MPU_InitStruct.Number = MPU_REGION_NUMBER0;
  MPU_InitStruct.BaseAddress = 0x0;
  MPU_InitStruct.Size = MPU_REGION_SIZE_4GB;
  MPU_InitStruct.SubRegionDisable = 0x87;
  MPU_InitStruct.TypeExtField = MPU_TEX_LEVEL0;
  MPU_InitStruct.AccessPermission = MPU_REGION_NO_ACCESS;
  MPU_InitStruct.DisableExec = MPU_INSTRUCTION_ACCESS_DISABLE;
  MPU_InitStruct.IsShareable = MPU_ACCESS_SHAREABLE;
  MPU_InitStruct.IsCacheable = MPU_ACCESS_NOT_CACHEABLE;
  MPU_InitStruct.IsBufferable = MPU_ACCESS_NOT_BUFFERABLE;

  HAL_MPU_ConfigRegion(&MPU_InitStruct);
  /* Enables the MPU */
  HAL_MPU_Enable(MPU_PRIVILEGED_DEFAULT);

}

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
	/* User can add his own implementation to report the HAL error return state */
	__disable_irq();
	while (1) {
	}
  /* USER CODE END Error_Handler_Debug */
}
#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
