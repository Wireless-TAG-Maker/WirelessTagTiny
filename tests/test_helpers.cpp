#include <cassert>
#include <cstring>
#include <type_traits>
#include "WirelessTagTiny.h"
#include "SD_MMC.h"
#include "SD.h"
#include "core/BoardConfig.h"
#if defined(WTT_USE_SLOT0)
#include <esp32-hal-periman.h>
#include <esp_vfs_fat.h>
#endif

// Existing sketches must see all eight original signatures and the same singleton.
using Board = WirelessTagTinyClass;
static_assert(std::is_same_v<decltype(Tiny), Board>);
static_assert(std::is_same_v<decltype(&Board::begin), bool (Board::*)()>);
static_assert(std::is_same_v<decltype(&Board::setRGB), void (Board::*)(uint8_t, uint8_t, uint8_t)>);
static_assert(std::is_same_v<decltype(&Board::clearRGB), void (Board::*)()>);
static_assert(std::is_same_v<decltype(&Board::buttonPressed), bool (Board::*)() const>);
static_assert(std::is_same_v<decltype(&Board::boardName), const char *(Board::*)() const>);
static_assert(std::is_same_v<decltype(&Board::beginSD), bool (Board::*)()>);
static_assert(std::is_same_v<decltype(&Board::beginSDMMC), bool (Board::*)(uint32_t)>);
static_assert(std::is_same_v<decltype(&Board::sd), fs::FS *(Board::*)() const>);
static_assert(std::is_same_v<decltype(&Board::endSD), void (Board::*)()>);

int pinCalls = 0, readLevel = 1, lastPin = -1, lastMode = -1, readPin = -1;
int rgbCalls = 0, rgbPin = -1, rgbOrder = -1, rgbR = -1, rgbG = -1, rgbB = -1;
MockSD SD_MMC;
MockSPISD SD;
int spiBeginCalls = 0, spiEndCalls = 0, spiCLK = -1, spiMISO = -1, spiMOSI = -1, spiCS = -1;
bool spiOK = true;
int acquireCalls = 0, releaseCalls = 0, errorLogs = 0;
bool acquireOK = true, releaseOK = true;

void testButtonEvents();
void testDisplayTouch();

static void testBoard()
{
    assert(Tiny.sd() == nullptr && !Tiny.beginSD() && !Tiny.beginSDMMC());
    assert(!Tiny.buttonPressed() && readPin == -1);
    Tiny.setRGB(1, 2, 3);
    assert(rgbCalls == 0);
    assert(!std::strcmp(Tiny.boardName(), WT_BOARD_NAME));
    assert(Tiny.begin());
    assert(Tiny.begin());
    assert(pinCalls == 1 && lastPin == WT_BUTTON_PIN && lastMode == INPUT_PULLUP);
    assert(!Tiny.buttonPressed() && readPin == WT_BUTTON_PIN);
    readLevel = 0;
    assert(Tiny.buttonPressed());
    readLevel = 1;
    assert(!Tiny.buttonPressed());

    Tiny.setRGB(1, 2, 3);
    assert(rgbCalls == 1 && rgbPin == WT_RGB_PIN && rgbOrder == 5);
    assert(rgbR == 1 && rgbG == 2 && rgbB == 3);
    Tiny.clearRGB();
    assert(rgbCalls == 2 && rgbR == 0 && rgbG == 0 && rgbB == 0);
}

static void testStorage()
{
    assert(!Tiny.beginSDMMC(0) && !Tiny.beginSDMMC(10000) && !Tiny.beginSDMMC(40001));
    assert(SD_MMC.pinCalls == 0 && spiBeginCalls == 0);
#if WT_HAS_SDMMC && WT_SD_USE_SPI
    padsOK = false;
    assert(!Tiny.beginSD() && !padsOn && !spiBeginCalls);
    padsOK = true;
    busyPin = WT_SD_D3;
    assert(!Tiny.beginSD() && !padsOn && busyPin == WT_SD_D3);
    busyPin = -1;
    spiOK = false;
    assert(!Tiny.beginSD() && Tiny.sd() == nullptr);
    assert(SD.beginCalls == 0 && spiEndCalls == 1 && !padsOn);
    spiOK = true;
    SD.mountOK = false;
    assert(!Tiny.beginSD() && Tiny.sd() == nullptr);
    assert(spiEndCalls == 2 && SD.endCalls == 1 && !padsOn);
    SD.mountOK = true;
    assert(Tiny.beginSD() && Tiny.sd() == &SD && padsOn);
    assert(!Tiny.beginSDMMC() && Tiny.sd() == &SD);
    assert(spiCLK == WT_SD_SPI_SCK && spiMISO == WT_SD_SPI_MISO);
    assert(spiMOSI == WT_SD_SPI_MOSI && spiCS == WT_SD_SPI_CS);
    const int calls = SD.beginCalls;
    assert(Tiny.beginSD() && SD.beginCalls == calls);
    busyPin = WT_SD_D3;
    padsReleaseOK = false;
    Tiny.endSD();
    assert(busyPin == -1 && padsOn && !Tiny.beginSDMMC());
    padsReleaseOK = true;
    Tiny.endSD();
    assert(!padsOn);
    assert(Tiny.sd() == nullptr && SD.endCalls == 2 && spiEndCalls == 3);
    assert(SD_MMC.pinCalls == 0 && SD_MMC.powerCalls == 0 && SD_MMC.beginCalls == 0);
#elif defined(WTT_USE_SDMMC)
    SD_MMC.pinsOK = false;
    assert(!Tiny.beginSD() && SD_MMC.powerCalls == 0 && SD_MMC.beginCalls == 0);
    SD_MMC.pinsOK = true;
    SD_MMC.powerOK = false;
    assert(!Tiny.beginSD() && SD_MMC.beginCalls == 0);
    SD_MMC.powerOK = true;
    SD_MMC.mountOK = false;
    assert(!Tiny.beginSD());
    Tiny.endSD();
    assert(SD_MMC.endCalls == 0);
    SD_MMC.mountOK = true;
    assert(Tiny.beginSD() && SD_MMC.power == WT_SD_LDO_CHANNEL);
    assert(Tiny.beginSDMMC() && SD_MMC.frequency == 20000 && !Tiny.beginSDMMC(40000));
    const int calls = SD_MMC.beginCalls;
    assert(Tiny.beginSD() && SD_MMC.beginCalls == calls);
    assert(Tiny.sd() == &SD_MMC);
    Tiny.endSD();
    Tiny.endSD();
    assert(Tiny.sd() == nullptr && SD_MMC.endCalls == 1);
    assert(Tiny.beginSDMMC(40000) && SD_MMC.frequency == 40000);
    Tiny.endSD();
    assert(spiBeginCalls == 0 && SD.beginCalls == 0);
#elif !WT_HAS_SDMMC
    // Socketless boards must never touch either bus or the pad LDO.
    assert(!Tiny.beginSDMMC());
    assert(!Tiny.beginSD());
    assert(!Tiny.beginSD());
    Tiny.endSD();
    Tiny.endSD();
    assert(Tiny.sd() == nullptr);
    assert(SD_MMC.pinCalls == 0 && SD_MMC.powerCalls == 0);
    assert(SD_MMC.beginCalls == 0 && SD_MMC.endCalls == 0);
    assert(acquireCalls == 0 && releaseCalls == 0);
    assert(spiBeginCalls == 0 && spiEndCalls == 0 && SD.beginCalls == 0);
#endif

#if defined(WTT_USE_SLOT0)
    const int initialResets = resets;
    busyPin = WT_SD_D1;
    assert(!Tiny.beginSDMMC() && !acquireCalls);
    busyPin = -1;
    acquireOK = false;
    assert(!Tiny.beginSDMMC() && !preparing && !attached && resets == initialResets);
    acquireOK = true;
    mountOK = false;
    assert(!Tiny.beginSDMMC() && !attached && !mounted && resets == initialResets + 1);
    mountOK = true;
    mockCard.log_bus_width = 0;
    assert(!Tiny.beginSDMMC() && !attached && !mounted && !Tiny.sd());
    mockCard.log_bus_width = 2;
#if defined(CONFIG_IDF_TARGET_ESP32S31)
    assert(Tiny.beginSD() && !spiBeginCalls);
#endif
    assert(Tiny.beginSDMMC() && lastKHz == 20000 && attached && mounted);
    fs::FS *fs = Tiny.sd();
    assert(fs && !std::strcmp(fs->_impl->path, "/sdcard"));
    assert(Tiny.beginSD() && Tiny.beginSDMMC() && !Tiny.beginSDMMC(40000));
    resetOK = false;
    Tiny.endSD();
    assert(!Tiny.sd() && !fs->_impl->path && !mounted && attached);
    assert(!Tiny.beginSD() && !Tiny.beginSDMMC());
    resetOK = true;
    releaseOK = false;
    assert(!Tiny.beginSDMMC() && attached);
    releaseOK = true;
    Tiny.endSD();
    assert(!attached && Tiny.beginSDMMC(40000) && lastKHz == 40000);
    Tiny.endSD();
    Tiny.endSD();
    assert(!attached && !mounted && Tiny.sd() == nullptr);
    assert(SD_MMC.beginCalls == 0);
#endif
}

int main()
{
    testButtonEvents();
    testDisplayTouch();
    testBoard();
    testStorage();
}
