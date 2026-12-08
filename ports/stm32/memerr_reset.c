/*
 * This file is part of the MicroPython project, http://micropython.org/
 *
 * The MIT License (MIT)
 *
 * Copyright (c) 2026 Allume Energy
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#include "py/runtime.h"
#include "py/gc.h"
#include "py/mpprint.h"
#include "py/mphal.h"
#include "uart.h"
#include "powerctrl.h"

#if MICROPY_MEMERR_HARD_RESET

#if MICROPY_MEMERR_HARD_RESET_RECORD
// The record lives in RTC backup registers so it survives the reset.
// The magic word is written last, so a partly written record is never valid.
#define MEMERR_RESET_MAGIC (0x4f4f4d52)
#define MEMERR_RESET_REG_MAGIC (RTC->BKP2R)
#define MEMERR_RESET_REG_NUM_BYTES (RTC->BKP3R)
#define MEMERR_RESET_REG_FREE (RTC->BKP4R)
#define MEMERR_RESET_REG_MAX_FREE (RTC->BKP5R)
#endif

static bool memerr_reset_armed = false;

static void memerr_reset_uart_strn(void *env, const char *str, size_t len) {
    uart_tx_strn((machine_uart_obj_t *)env, str, len);
}

void mp_memerr_hard_reset(size_t num_bytes) {
    if (!memerr_reset_armed) {
        return;
    }

    gc_info_t info;
    gc_info(&info);
    size_t max_free = (info.max_free * MICROPY_BYTES_PER_GC_BLOCK);

    #if MICROPY_MEMERR_HARD_RESET_RECORD
    HAL_PWR_EnableBkUpAccess();
    MEMERR_RESET_REG_NUM_BYTES = num_bytes;
    MEMERR_RESET_REG_FREE = info.free;
    MEMERR_RESET_REG_MAX_FREE = max_free;
    MEMERR_RESET_REG_MAGIC = MEMERR_RESET_MAGIC;
    #endif

    // Straight to the REPL UART: dupterm streams run Python code, which could allocate.
    machine_uart_obj_t *uart = MP_STATE_PORT(pyb_stdio_uart);
    if (uart != NULL) {
        mp_print_t print = {uart, memerr_reset_uart_strn};
        mp_printf(&print, "\r\nMemoryError: allocating %u bytes (free %u, max free %u); hard reset\r\n",
            (uint)num_bytes, (uint)info.free, (uint)max_free);
    }

    powerctrl_mcu_reset();
}

// memerr_reset.arm(enable)
static mp_obj_t memerr_reset_arm(mp_obj_t enable_in) {
    memerr_reset_armed = mp_obj_is_true(enable_in);
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_1(memerr_reset_arm_obj, memerr_reset_arm);

#if MICROPY_MEMERR_HARD_RESET_RECORD
// memerr_reset.record() -> (num_bytes, free, max_free) or None
static mp_obj_t memerr_reset_record(void) {
    if (MEMERR_RESET_REG_MAGIC != MEMERR_RESET_MAGIC) {
        return mp_const_none;
    }
    mp_obj_t items[3] = {
        mp_obj_new_int_from_uint(MEMERR_RESET_REG_NUM_BYTES),
        mp_obj_new_int_from_uint(MEMERR_RESET_REG_FREE),
        mp_obj_new_int_from_uint(MEMERR_RESET_REG_MAX_FREE),
    };
    return mp_obj_new_tuple(3, items);
}
static MP_DEFINE_CONST_FUN_OBJ_0(memerr_reset_record_obj, memerr_reset_record);

// memerr_reset.clear()
static mp_obj_t memerr_reset_clear(void) {
    HAL_PWR_EnableBkUpAccess();
    MEMERR_RESET_REG_MAGIC = 0;
    MEMERR_RESET_REG_NUM_BYTES = 0;
    MEMERR_RESET_REG_FREE = 0;
    MEMERR_RESET_REG_MAX_FREE = 0;
    return mp_const_none;
}
static MP_DEFINE_CONST_FUN_OBJ_0(memerr_reset_clear_obj, memerr_reset_clear);
#endif // MICROPY_MEMERR_HARD_RESET_RECORD

static const mp_rom_map_elem_t memerr_reset_module_globals_table[] = {
    { MP_ROM_QSTR(MP_QSTR___name__), MP_ROM_QSTR(MP_QSTR_memerr_reset) },
    { MP_ROM_QSTR(MP_QSTR_arm), MP_ROM_PTR(&memerr_reset_arm_obj) },
    #if MICROPY_MEMERR_HARD_RESET_RECORD
    { MP_ROM_QSTR(MP_QSTR_record), MP_ROM_PTR(&memerr_reset_record_obj) },
    { MP_ROM_QSTR(MP_QSTR_clear), MP_ROM_PTR(&memerr_reset_clear_obj) },
    #endif
};
static MP_DEFINE_CONST_DICT(memerr_reset_module_globals, memerr_reset_module_globals_table);

const mp_obj_module_t memerr_reset_module = {
    .base = { &mp_type_module },
    .globals = (mp_obj_dict_t *)&memerr_reset_module_globals,
};

MP_REGISTER_MODULE(MP_QSTR_memerr_reset, memerr_reset_module);

#endif // MICROPY_MEMERR_HARD_RESET
