#include <cassert>
#include <cstring>
#include <type_traits>
#include "WirelessTagTiny.h"
#include "SD_MMC.h"
#include "SD.h"

// Existing sketches must see all eight original signatures and the same singleton.
using Board = WirelessTagTinyClass;
static_assert(std::is_same_v<decltype(Tiny), Board>);
static_assert(std::is_same_v<decltype(&Board::begin), bool (Board::*)()>);
static_assert(std::is_same_v<decltype(&Board::setRGB), void (Board::*)(uint8_t, uint8_t, uint8_t)>);
static_assert(std::is_same_v<decltype(&Board::clearRGB), void (Board::*)()>);
static_assert(std::is_same_v<decltype(&Board::buttonPressed), bool (Board::*)() const>);
static_assert(std::is_same_v<decltype(&Board::boardName), const char *(Board::*)() const>);
static_assert(std::is_same_v<decltype(&Board::beginSD), bool (Board::*)()>);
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

static void testBoard()
{
    assert(Tiny.sd() == nullptr && !Tiny.beginSD());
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
    assert(SD_MMC.pinCalls == 0 && spiBeginCalls == 0);
#if WT_HAS_SDMMC && WT_SD_USE_SPI
    spiOK = false;
    assert(!Tiny.beginSD() && Tiny.sd() == nullptr);
    assert(SD.beginCalls == 0 && spiEndCalls == 1);
    spiOK = true;
    SD.mountOK = false;
    assert(!Tiny.beginSD() && Tiny.sd() == nullptr);
    assert(spiEndCalls == 2 && SD.endCalls == 1);
    SD.mountOK = true;
    assert(Tiny.beginSD() && Tiny.sd() == &SD);
    assert(spiCLK == WT_SD_SPI_SCK && spiMISO == WT_SD_SPI_MISO);
    assert(spiMOSI == WT_SD_SPI_MOSI && spiCS == WT_SD_SPI_CS);
    const int calls = SD.beginCalls;
    assert(Tiny.beginSD() && SD.beginCalls == calls);
    Tiny.endSD();
    Tiny.endSD();
    assert(Tiny.sd() == nullptr && SD.endCalls == 2 && spiEndCalls == 3);
    assert(SD_MMC.pinCalls == 0 && SD_MMC.powerCalls == 0 && SD_MMC.beginCalls == 0);
#elif WT_HAS_SDMMC && !defined(CONFIG_IDF_TARGET_ESP32S31)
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
    const int calls = SD_MMC.beginCalls;
    assert(Tiny.beginSD() && SD_MMC.beginCalls == calls);
    assert(Tiny.sd() == &SD_MMC);
    Tiny.endSD();
    Tiny.endSD();
    assert(Tiny.sd() == nullptr && SD_MMC.endCalls == 1);
    assert(spiBeginCalls == 0 && SD.beginCalls == 0);
#else
    // Socketless boards and S31 must never touch either bus or the pad LDO.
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
}

int main()
{
    testButtonEvents();
    testBoard();
    testStorage();
}
