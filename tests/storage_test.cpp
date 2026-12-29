// SPDX-License-Identifier: GPL-3.0-or-later
// SD cards and flash chips on SPI.
#include "devices/files.h"
#include "station.h"

#include <catch2/matchers/catch_matchers_string.hpp>

using Catch::Matchers::ContainsSubstring;
using devices::Files;
using namespace test;

namespace {

// An ESP32 with a chip on SCK 18, MISO 19, MOSI 23 and CS 5.
struct Storage : Station {
  explicit Storage(const char *type) { add(type, std::string_view(type) == "sdcard" ? std::vector<std::uint32_t>{kPlus, 0, 2, 3, 4, 5} : std::vector<std::uint32_t>{kPlus, 0, 5, 3, 4, 2}); }
  std::string sends(const std::string &body, const std::string &before = "#include <SD.h>\n#include <SPIMemory.h>\nSPIFlash flash(5);", double seconds = 0.5) {
    program(before, body, "delay(1000);", {{18, 2}, {19, 3}, {23, 4}, {5, 5}});
    run(seconds);
    if (const auto &error = boards.machine(esp)->error()) return std::to_string(error->line) + ": " + error->text;
    std::string text = output(esp);
    std::erase(text, '\r');
    return text + notes();
  }
  Files files() { return Files::from(boards.memory(circuit.analogItems[0])); }
};
std::string textOf(const Files::Entry *entry) { return entry ? std::string(entry->data.begin(), entry->data.end()) : "?"; }
std::vector<std::uint8_t> bytesOf(std::string_view text) { return {text.begin(), text.end()}; }

} // namespace

TEST_CASE("files and folders of a card", "[storage]") {
  using Result = Files::Result;
  Files f;
  CHECK(f.create("log.txt") == Result::BadName);
  CHECK(f.create("/a:b") == Result::BadName);
  CHECK(f.create("/data/log.txt") == Result::Missing);
  CHECK(f.makeFolder("/data/") == Result::Done);
  CHECK(f.create("/data/log.txt") == Result::Done);
  CHECK(f.makeFolder("/Data") == Result::Exists);
  CHECK(f.write("/DATA/LOG.TXT", 0, bytesOf("hello")) == Result::Done);
  CHECK(f.write("/data/log.txt", 3, bytesOf("p me")) == Result::Done);
  CHECK(f.write("/data/log.txt", 0xFFFFFFFF, bytesOf("!")) == Result::Done);
  CHECK(textOf(f.find("/data/log.txt")) == "help me!");
  CHECK(f.remove("/data", true) == Result::NotEmpty);
  CHECK(f.remove("/data", false) == Result::WrongKind);
  CHECK(f.rename("/data", "/data/in") == Result::BadName);
  CHECK(f.rename("/data", "/old") == Result::Done);
  CHECK(f.in("/") == std::vector<std::string>{"/old"});
  CHECK(f.in("/old") == std::vector<std::string>{"/old/log.txt"});
  CHECK(f.rename("/old/log.txt", "/old/LOG.txt") == Result::Done);
  CHECK(f.in("/old") == std::vector<std::string>{"/old/LOG.txt"});
  const auto bytes = f.bytes();
  CHECK(bytes.size() == f.used());
  CHECK(Files::from(bytes).all() == f.all());
  for (std::size_t n = 0; n < bytes.size(); ++n) CHECK(Files::from(std::span(bytes).first(n)).all().size() < 2);
  CHECK(f.create("/big") == Result::Done);
  CHECK(f.write("/big", 0, std::vector<std::uint8_t>(Files::kCapacity)) == Result::Full);
  CHECK(f.write("/big", 0, std::vector<std::uint8_t>(Files::kCapacity - f.used())) == Result::Done);
  CHECK(f.used() == Files::kCapacity);
  CHECK(f.makeFolder("/more") == Result::Full);
}

TEST_CASE("a program writes and reads files on an SD card", "[storage]") {
  Storage b("sdcard");
  CHECK(b.sends(R"(
    Serial.println(SD.begin(5)); Serial.println(SD.cardType() == CARD_SDHC); Serial.println((int)(SD.cardSize() / 1024));
    File f = SD.open("/log.txt", FILE_WRITE); f.println("first"); f.print(12); f.printf(" %.1f", 2.5); f.close();
    f = SD.open("/log.txt", FILE_APPEND); f.write('!'); f.println(); f.close();
    f = SD.open("/log.txt"); Serial.println(f.size()); Serial.println(f.name()); while (f.available()) Serial.write(f.read()); f.close();
    Serial.println(SD.exists("/none")); Serial.println((bool)SD.open("/none")); SD.mkdir("/data"); SD.rename("/log.txt", "/data/old.txt");
    f = SD.open("/data/old.txt"); Serial.println(f.readStringUntil('\n')); Serial.println(f.parseInt()); Serial.println(f.parseFloat()); f.seek(0); Serial.println((char)f.peek()); f.close();
    File root = SD.open("/"); for (File one = root.openNextFile(); one; one = root.openNextFile()) { Serial.print(one.path()); Serial.println(one.isDirectory()); })") ==
        "1\n1\n1024\n16\nlog.txt\nfirst\n12 2.5!\n0\n0\nfirst\n12\n2.50\nf\n/data1\n");
  CHECK(textOf(b.files().find("/data/old.txt")) == "first\r\n12 2.5!\r\n");
}

TEST_CASE("the functions of the usual example with fs::FS", "[storage]") {
  Storage b("sdcard");
  CHECK(b.sends(R"(if (!SD.begin()) return; writeFile(SD, "/hello.txt", "Hello "); appendFile(SD, "/hello.txt", "World"); readFile(SD, "/hello.txt"); createDir(SD, "/mydir"); listDir(SD, "/", 1);
    static uint8_t block[512]; File f = SD.open("/test.bin", FILE_WRITE); for (int i = 0; i < 20; i++) f.write(block, 512); f.close(); f = SD.open("/test.bin"); size_t left = f.size(); while (left) left -= f.read(block, min(left, sizeof(block))); Serial.println(SD.usedBytes() > 10240);)",
                R"(#include "FS.h"
    #include "SD.h"
    #include "SPI.h"
    void writeFile(fs::FS &fs, const char *path, const char *message) { File file = fs.open(path, FILE_WRITE); if (!file) { Serial.println("no"); return; } Serial.println(file.print(message) ? "written" : "failed"); file.close(); }
    void appendFile(fs::FS &fs, const char *path, const char *message) { fs::File file = fs.open(path, FILE_APPEND); file.print(message); file.close(); }
    void readFile(fs::FS &fs, const char *path) { File file = fs.open(path); while (file.available()) { Serial.write(file.read()); } Serial.println(); file.close(); }
    void createDir(fs::FS &fs, const char *path) { Serial.println(fs.mkdir(path)); }
    void listDir(fs::FS &fs, const char *dirname, uint8_t levels) { File root = fs.open(dirname); if (!root) return; if (!root.isDirectory()) return; File file = root.openNextFile(); while (file) { if (file.isDirectory()) { Serial.print("DIR "); Serial.println(file.name()); if (levels) listDir(fs, file.path(), levels - 1); } else { Serial.print(file.name()); Serial.println(file.size()); } file = root.openNextFile(); } })") ==
        "written\nHello World\n1\nhello.txt11\nDIR mydir\n1\n");
}

TEST_CASE("mistakes with an SD card are explained", "[storage]") {
  Storage b("sdcard");
  SECTION("no begin") { CHECK_THAT(b.sends("Serial.println((bool)SD.open(\"/a\", FILE_WRITE));"), ContainsSubstring("0\n[The SD card is not ready: SD.begin() is missing")); }
  SECTION("no slash") { CHECK_THAT(b.sends("SD.begin(5); Serial.println((bool)SD.open(\"a.txt\", FILE_WRITE));"), ContainsSubstring("0\n[The name \"a.txt\" needs a / at its front: \"/a.txt\".]")); }
  SECTION("no folder") { CHECK_THAT(b.sends("SD.begin(5); Serial.println((bool)SD.open(\"/x/a.txt\", FILE_WRITE)); Serial.println((bool)SD.open(\"/x/a.txt\", FILE_WRITE, true));"), ContainsSubstring("0\n1\n[The folder of \"/x/a.txt\" does not exist.")); }
  SECTION("another CS") { CHECK_THAT(b.sends("Serial.println(SD.begin(4));"), ContainsSubstring("0\n[SPI sends, but no chip is selected.")); }
  SECTION("MISO is open") {
    b.circuit.analogParts[0].nets[3] = kOpen;
    CHECK_THAT(b.sends("Serial.println(SD.begin(5));"), ContainsSubstring("0\n[The output of the chip is not connected to MISO (GPIO 19).]"));
  }
  SECTION("full") { CHECK_THAT(b.sends("SD.begin(5, SPI, 25000000); static uint8_t a[4096]; File f = SD.open(\"/a\", FILE_WRITE); int n = 0; while (f.write(a, 4096)) n++; Serial.println(n);", "#include <SD.h>", 2), ContainsSubstring("255\n[The SD card is full")); }
}

TEST_CASE("an SD card keeps its files without supply, but must begin again", "[storage]") {
  Storage b("sdcard");
  b.circuit.netCount = 8;
  b.circuit.analogParts[0].nets[0] = 7;
  const std::size_t supply = b.part("battery", {7, 0}, {3.3, 0.1});
  b.program("#include <SD.h>", "SD.begin(5); File f = SD.open(\"/a\", FILE_WRITE); f.print(\"x\"); delay(100); Serial.println(SD.exists(\"/a\")); Serial.println(SD.begin(5)); Serial.println(SD.exists(\"/a\"));", "delay(1000);", {{18, 2}, {19, 3}, {23, 4}, {5, 5}});
  for (const double volts : {3.3, 0.0, 3.3}) {
    b.circuit.analogParts[supply].values[0] = volts;
    b.apply();
    b.run(0.05);
  }
  CHECK(b.output(b.esp) == "0\r\n1\r\n1\r\n");
}

TEST_CASE("a W25Q80 must be erased before it is written again", "[storage]") {
  Storage c("w25q80");
  CHECK_THAT(c.sends(R"(Serial.println(flash.begin()); Serial.println(flash.getJEDECID(), HEX); Serial.println(flash.getCapacity());
    Serial.println(flash.writeByte(5000, 0xF0)); Serial.println(flash.readByte(5000)); Serial.println(flash.writeByte(5000, 0x3C)); Serial.println(flash.readByte(5000), HEX); Serial.println(flash.eraseSector(5000)); Serial.println(flash.readByte(5000));
    String text = "over the end of a page", back; flash.writeStr(250, text); flash.readStr(250, back); Serial.println(back); flash.writeAnything(9000, 2.5f); float v; flash.readAnything(9000, v); Serial.println(v);)"),
             ContainsSubstring("1\nEF4014\n1048576\n1\n240\n0\n30\n1\n255\nover the end of a page\n2.50\n[This place of the flash memory was not empty"));
  CHECK(c.boards.memory(c.circuit.analogItems[0]).size() == 9004);
}
