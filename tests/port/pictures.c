/* Drive the real Kamui interrupt handler with a register bus in RAM.
 * No rasterization is needed. Only the device's transitions between
 * slots can tell us when the display chose the submitted picture. */
#include <assert.h>
#include <kamui_buffer.h>

static KMUINT32 bus[0x10000 / 4];
static KMDWORD wide_bus[0x10000 / 4];
#define REG32(address) bus[((address) & 0xffff) / 4]
#define REG_LONG(address) wide_bus[((address) & 0xffff) / 4]
#include "sdk/ninja/interupt_kamui_lib.c"

volatile struct kmi_device_extension kmiDeviceExtension;
static struct kmi_list_bases bases;
struct kmi_list_bases *kmiVertexBuff = &bases;
KMDWORD **kmiCurrentVertexBuff;
static KMDWORD packet[PACKET_WORDS];
static int rebuilds;

void kmiExCallBackFunc(PKMCALLBACKFUNC callback, void *arg)
{
    if (callback) {
        callback(arg);
    }
}
void kmiFlipVertexBuffer(KMDWORD bank)
{
}
void kmiMemCopy4(void *dst, const void *src, KMDWORD size)
{
    assert(0);
}
void kmiMemCopy8(KMDWORD *dst, const KMDWORD *src, KMDWORD size)
{
    assert(0);
}
void kmiFatalErrorEntry(KMDWORD code)
{
    assert(0);
}
KMINT32 kmiDMAHazardReset(void)
{
    return 0;
}
KMINT32 kmiExecuteDMAChain(void)
{
    return 0;
}
KMSTATUS kmQueryFinishFlushVertexBuffer(void)
{
    return KMSTATUS_SUCCESS;
}
KMINT32 kmiWriteRegister(KMDWORD reg, KMDWORD value)
{
    return 0;
}
KMDWORD kmiReadRegister(KMDWORD reg)
{
    return 0;
}

KMUINT32 kmiDMAtoTARequest(KMDWORD target, const KMDWORD *source, KMUINT32 size,
                           KMDWORD flags, KMI_DMA_HANDLE **handle)
{
    assert(0);
    return 0;
}

void kmiCreateRegionArray(KMDWORD width, KMDWORD height, KMDWORD slot,
                          KMINT32 unused, KMINT32 bank, KMDWORD order)
{
    rebuilds++;
}

#define DEVICE kmiDeviceExtension

static void interrupt(Uint32 bits)
{
    TCNT0 -= 100;
    NORMAL_STATUS = bits;
    ERROR_PENDING = 0;
    assert(kmiInterruptHandlerSH() == 0);
}

static void reset_slots(void)
{
    KMI_RESET_SLOTS();
    DEVICE.render_busy = DEVICE.ta_busy = 0;
    DEVICE.render_timeout = DEVICE.vertex_timeout = 10;
    slot_busy = 0;
}

/* Put an empty submission past the TA so a blank can start it. */
static void ready(Uint32 slot)
{
    DEVICE.write_slot = slot;
    assert(kmRender() == KMSTATUS_SUCCESS);
    DEVICE.slot_state[slot] = KMI_FRAME_TA_DONE;
}

/* The game sets the timeout to ten checks. Zero takes a separate
 * reset path that can start a successor before handling the old end. */
static void interrupted_render(int timeout, int successor)
{
    Uint32 timeouts = kmiIntStatisticData.render_timeouts;
    int i;

    reset_slots();
    ready(0);
    interrupt(VBLANK);
    assert(DEVICE.slot_state[0] == KMI_FRAME_RENDERING);
    if (successor) {
        ready(1);
    }
    DEVICE.render_timeout = timeout;
    for (i = 0; i < timeout; i++) {
        interrupt(VBLANK);
    }
    rebuilds = 0;
    SOFT_RESET = 99;
    interrupt(VBLANK | RENDER_END);
    assert(kmiIntStatisticData.render_timeouts == timeouts);
    assert(!rebuilds && SOFT_RESET == 99);
    assert(!DEVICE.render_busy && DEVICE.render_slot == 0);
    assert(DEVICE.slot_state[0] == KMI_FRAME_RENDERED);
    assert(DEVICE.slot_state[1] ==
           (successor ? KMI_FRAME_TA_DONE : KMI_FRAME_FREE));
    assert(kmiIntStatisticData.render_time == (timeout + 1) * 100);
    interrupt(VBLANK);
    if (successor) {
        assert(DEVICE.slot_state[1] == KMI_FRAME_RENDERING);
        interrupt(RENDER_END);
        interrupt(VBLANK);
    }
}

static void real_timeouts(void)
{
    Uint32 timeouts = kmiIntStatisticData.render_timeouts;
    Uint32 transfers = kmiIntStatisticData.ta_timeouts;
    int i;

    /* Without an end, the eleventh check still resets both banks. */
    reset_slots();
    ready(0);
    interrupt(VBLANK);
    rebuilds = 0;
    for (i = 0; i <= DEVICE.render_timeout; i++) {
        interrupt(VBLANK);
    }
    assert(kmiIntStatisticData.render_timeouts == timeouts + 1);
    assert(rebuilds == 2 && DEVICE.slot_state[0] == KMI_FRAME_RENDERED);
    interrupt(VBLANK);

    /* An end on slot zero must still let a TA timeout free slot one. */
    reset_slots();
    ready(0);
    interrupt(VBLANK);
    DEVICE.ta_slot = 1;
    DEVICE.slot_state[1] = KMI_FRAME_TA;
    DEVICE.ta_busy = 1;
    DEVICE.vertex_timeout = DEVICE.render_timeout = 0;
    interrupt(VBLANK | RENDER_END);
    assert(DEVICE.slot_state[0] == KMI_FRAME_RENDERED);
    assert(DEVICE.slot_state[1] == KMI_FRAME_FREE && !DEVICE.ta_busy);
    assert(kmiIntStatisticData.ta_timeouts == transfers + 1);
    assert(kmiIntStatisticData.render_timeouts == timeouts + 1);
}

int main(void)
{
    DEVICE.capabilities = KMI_CAN_READ_ITP_CURRENT | KMI_CAN_READ_SYNC;
    DEVICE.fb_start[0] = 0x100000;
    DEVICE.fb_start[1] = 0x200000;
    TA_ITP_CURRENT = (KMDWORD)packet - VIEW_32BIT;
    TCNT0 = 300;
    interrupted_render(10, TRUE);
    interrupted_render(0, TRUE);
    interrupted_render(0, FALSE);
    real_timeouts();
    return 0;
}
