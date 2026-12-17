/* Copyright 2026 Wine-NX contributors. LGPL-2.1-or-later.
 * The Switch controller behind Wine's XInput DLLs: player 1's pad, handheld
 * or docked. */
#include <pthread.h>
#include <string.h>
#include <switch.h>
#include "ntstatus.h"
#define WIN32_NO_STATUS
#include "windef.h"
#include "winternl.h"
#include "xinput.h"
#include "wine/unixlib.h"
#include "../../dlls/xinput1_3/nx_pad.h"

_Static_assert( NX_PAD_A == HidNpadButton_A && NX_PAD_B == HidNpadButton_B && NX_PAD_X == HidNpadButton_X &&
                NX_PAD_Y == HidNpadButton_Y && NX_PAD_STICKL == HidNpadButton_StickL &&
                NX_PAD_STICKR == HidNpadButton_StickR && NX_PAD_L == HidNpadButton_L &&
                NX_PAD_R == HidNpadButton_R && NX_PAD_ZL == HidNpadButton_ZL && NX_PAD_ZR == HidNpadButton_ZR &&
                NX_PAD_PLUS == HidNpadButton_Plus && NX_PAD_MINUS == HidNpadButton_Minus &&
                NX_PAD_LEFT == HidNpadButton_Left && NX_PAD_UP == HidNpadButton_Up &&
                NX_PAD_RIGHT == HidNpadButton_Right && NX_PAD_DOWN == HidNpadButton_Down,
                "nx_pad.h button bits match libnx" );

/* When a program last read the pad through XInput, in system ticks. While it is
 * recent the runtime stops turning the pad into keys and mouse clicks
 * (wine_nx_pointer_poll in runtime.c), so the program does not get both. */
u64 wine_nx_xinput_last_poll;
int wine_nx_xinput_vibration_enabled = 1;
int wine_nx_xinput_button_layout = 0;  /* 0 = Xbox (positional), 1 = Nintendo (A/B & X/Y swapped), 2 = Swap A/B only */

static pthread_mutex_t pad_mutex = PTHREAD_MUTEX_INITIALIZER;
/* The floating keyboard (osk.c). */
int wine_nx_osk_visible( void );

static PadState pad;
static int pad_ready;
static XINPUT_GAMEPAD last_gamepad;
static DWORD packet;
static HidVibrationDeviceHandle vib_handles[2];
static s32 vib_count;
static HidNpadIdType vib_npad_id;
static HidNpadStyleTag vib_style_tag;
static int vib_active;

static NTSTATUS nx_xinput_get_state_unix( void *args )
{
    struct nx_xinput_state_params *params = args;
    XINPUT_GAMEPAD gamepad;

    params->connected = 0;
    if (params->index) return STATUS_SUCCESS;  /* player 1 only */
    {
        /* Said once: whether a program reads the controller this way at all is
         * the first thing to know when it does not answer to it. */
        extern void wine_nx_runtime_trace( const char *msg );
        static int announced;

        if (!__atomic_exchange_n( &announced, 1, __ATOMIC_RELAXED ))
            wine_nx_runtime_trace( "[XINPUT] the program reads the controller through XInput" );
    }
    pthread_mutex_lock( &pad_mutex );
    if (!pad_ready)
    {
        padConfigureInput( 1, HidNpadStyleSet_NpadStandard );
        padInitializeDefault( &pad );
        pad_ready = 1;
    }
    padUpdate( &pad );
    if (padIsConnected( &pad ))
    {
        HidAnalogStickState left = padGetStickPos( &pad, 0 ), right = padGetStickPos( &pad, 1 );
        u64 raw_buttons = padGetButtons( &pad );

        if (wine_nx_xinput_button_layout == 1 || wine_nx_xinput_button_layout == 2)
        {
            u64 swapped = raw_buttons & ~(NX_PAD_A | NX_PAD_B);
            if (raw_buttons & NX_PAD_A) swapped |= NX_PAD_B;
            if (raw_buttons & NX_PAD_B) swapped |= NX_PAD_A;
            if (wine_nx_xinput_button_layout == 1)
            {
                swapped &= ~(NX_PAD_X | NX_PAD_Y);
                if (raw_buttons & NX_PAD_X) swapped |= NX_PAD_Y;
                if (raw_buttons & NX_PAD_Y) swapped |= NX_PAD_X;
            }
            raw_buttons = swapped;
        }
        nx_xinput_map( raw_buttons, left.x, left.y, right.x, right.y, &gamepad );
        /* The floating keyboard has the controller while it is up (osk.c). */
        if (wine_nx_osk_visible()) memset( &gamepad, 0, sizeof(gamepad) );
        if (memcmp( &gamepad, &last_gamepad, sizeof(gamepad) ))
        {
            last_gamepad = gamepad;
            packet++;
        }
        params->connected = 1;
        params->state.dwPacketNumber = packet;
        params->state.Gamepad = gamepad;
        wine_nx_xinput_last_poll = armGetSystemTick();
    }
    pthread_mutex_unlock( &pad_mutex );
    return STATUS_SUCCESS;
}

static void xinput_vibration_init_locked( void )
{
    HidNpadIdType id;
    HidNpadStyleTag tag;
    s32 want;

    if (padIsHandheld( &pad ))
    {
        id = HidNpadIdType_Handheld;
        tag = HidNpadStyleTag_NpadHandheld;
        want = 2;
    }
    else
    {
        u32 style = padGetStyleSet( &pad );

        id = HidNpadIdType_No1;
        if (style & HidNpadStyleTag_NpadJoyDual)
        {
            tag = HidNpadStyleTag_NpadJoyDual;
            want = 2;
        }
        else if (style & HidNpadStyleTag_NpadFullKey)
        {
            tag = HidNpadStyleTag_NpadFullKey;
            want = 1;
        }
        else if (style & HidNpadStyleTag_NpadJoyLeft)
        {
            tag = HidNpadStyleTag_NpadJoyLeft;
            want = 1;
        }
        else if (style & HidNpadStyleTag_NpadJoyRight)
        {
            tag = HidNpadStyleTag_NpadJoyRight;
            want = 1;
        }
        else
        {
            vib_count = 0;
            return;
        }
    }
    if (vib_count && vib_npad_id == id && vib_style_tag == tag) return;
    if (R_SUCCEEDED( hidInitializeVibrationDevices( vib_handles, want, id, tag ) ))
    {
        vib_count = want;
        vib_npad_id = id;
        vib_style_tag = tag;
    }
    else if (want == 2 && R_SUCCEEDED( hidInitializeVibrationDevices( vib_handles, 1, id, tag ) ))
    {
        vib_count = 1;
        vib_npad_id = id;
        vib_style_tag = tag;
    }
    else
    {
        vib_count = 0;
    }
}

void wine_nx_xinput_stop_vibration( void )
{
    HidVibrationValue zero[2] = {0};

    pthread_mutex_lock( &pad_mutex );
    if (vib_count > 0)
    {
        zero[0].freq_low = zero[1].freq_low = 160.0f;
        zero[0].freq_high = zero[1].freq_high = 320.0f;
        hidSendVibrationValues( vib_handles, zero, vib_count );
        vib_active = 0;
    }
    pthread_mutex_unlock( &pad_mutex );
}

/* Maps XInput's left (low-frequency) and right (high-frequency) motors to
 * Switch HD Rumble when enabled in settings. */
static NTSTATUS nx_xinput_set_state_unix( void *args )
{
    struct nx_xinput_vibration_params *params = args;
    struct nx_xinput_state_params state = { .index = params->index };

    nx_xinput_get_state_unix( &state );
    params->connected = state.connected;
    if (!state.connected) return STATUS_SUCCESS;

    pthread_mutex_lock( &pad_mutex );
    if (wine_nx_xinput_vibration_enabled)
    {
        xinput_vibration_init_locked();
        if (vib_count > 0)
        {
            HidVibrationValue vals[2];
            float low = (float)params->vibration.wLeftMotorSpeed / 65535.0f;
            float high = (float)params->vibration.wRightMotorSpeed / 65535.0f;

            vals[0].amp_low = vals[1].amp_low = low;
            vals[0].freq_low = vals[1].freq_low = 160.0f;
            vals[0].amp_high = vals[1].amp_high = high;
            vals[0].freq_high = vals[1].freq_high = 320.0f;
            hidSendVibrationValues( vib_handles, vals, vib_count );
            vib_active = (params->vibration.wLeftMotorSpeed || params->vibration.wRightMotorSpeed);
        }
    }
    else if (vib_active && vib_count > 0)
    {
        HidVibrationValue zero[2] = {0};
        zero[0].freq_low = zero[1].freq_low = 160.0f;
        zero[0].freq_high = zero[1].freq_high = 320.0f;
        hidSendVibrationValues( vib_handles, zero, vib_count );
        vib_active = 0;
    }
    pthread_mutex_unlock( &pad_mutex );
    return STATUS_SUCCESS;
}

const unixlib_entry_t wine_nx_xinput_wow64_unix_funcs[] =
{
    nx_xinput_get_state_unix,
    nx_xinput_set_state_unix,
};
C_ASSERT( ARRAY_SIZE(wine_nx_xinput_wow64_unix_funcs) == nx_xinput_funcs_count );
const unsigned int wine_nx_xinput_wow64_unix_count = ARRAY_SIZE(wine_nx_xinput_wow64_unix_funcs);

const unixlib_entry_t wine_nx_xinput_unix_funcs[] =
{
    nx_xinput_get_state_unix,
    nx_xinput_set_state_unix,
};
C_ASSERT( ARRAY_SIZE(wine_nx_xinput_unix_funcs) == nx_xinput_funcs_count );
const unsigned int wine_nx_xinput_unix_count = ARRAY_SIZE(wine_nx_xinput_unix_funcs);
