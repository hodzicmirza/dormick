// Testovi jitter buffera.

#include "check.h"
#include "jitter_buffer.h"

using dormick::JitterBuffer;
using R = JitterBuffer::Result;

static std::string p(int n) { return "paket" + std::to_string(n); }

TEST(ceka_target_paketa_prije_reprodukcije) {
  JitterBuffer jb(3);
  std::string out;
  jb.push(0, p(0));
  CHECK(jb.pop(out) == R::Empty);
  jb.push(1, p(1));
  CHECK(jb.pop(out) == R::Empty);
  jb.push(2, p(2));
  CHECK(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(0));
  CHECK(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(1));
  CHECK(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(2));
  CHECK(jb.pop(out) == R::Empty);
}

TEST(slaze_pakete_po_redu) {
  JitterBuffer jb(3);
  jb.push(2, p(2));
  jb.push(0, p(0));
  jb.push(1, p(1));
  std::string out;
  for (int i = 0; i < 3; i++) {
    REQUIRE(jb.pop(out) == R::Packet);
    CHECK_EQ(out, p(i));
  }
}

TEST(izgubljen_paket_daje_lost) {
  JitterBuffer jb(2);
  jb.push(0, p(0));
  jb.push(2, p(2));  // 1 je izgubljen
  jb.push(3, p(3));
  std::string out;
  CHECK(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(0));
  CHECK(jb.pop(out) == R::Lost);
  CHECK(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(2));
  CHECK_EQ(jb.stats().lost, 1u);
}

TEST(zakasnjeli_paket_se_baca) {
  JitterBuffer jb(1);
  jb.push(0, p(0));
  std::string out;
  CHECK(jb.pop(out) == R::Packet);
  jb.push(2, p(2));
  CHECK(jb.pop(out) == R::Lost);    // 1 nije stigao
  CHECK(jb.pop(out) == R::Packet);  // 2
  jb.push(1, p(1));                 // 1 stize prekasno
  CHECK_EQ(jb.stats().late, 1u);
  CHECK_EQ(jb.size(), 0u);
}

TEST(duplikat_se_ignorise) {
  JitterBuffer jb(3);
  jb.push(5, p(5));
  jb.push(5, p(5));
  CHECK_EQ(jb.size(), 1u);
  CHECK_EQ(jb.stats().duplicate, 1u);
}

TEST(prelaz_preko_65535) {
  // seq je 16-bitni: poslije 65535 dolazi 0. Redoslijed mora ostati ispravan.
  JitterBuffer jb(3);
  jb.push(65534, p(65534));
  jb.push(65535, p(65535));
  jb.push(0, p(0));
  jb.push(1, p(1));
  std::string out;
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(65534));
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(65535));
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(0));
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(1));
}

TEST(prepun_bafer_baca_najstarije) {
  JitterBuffer jb(3, 10);
  for (int i = 0; i < 11; i++) jb.push(static_cast<uint16_t>(i), p(i));
  // 11 > 10: ostaju samo 3 najnovija (8, 9, 10).
  CHECK_EQ(jb.size(), 3u);
  CHECK_EQ(jb.stats().overflow, 8u);
  std::string out;
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(8));
}

TEST(prazan_bafer_ponovo_puni) {
  JitterBuffer jb(2);
  std::string out;
  jb.push(0, p(0));
  jb.push(1, p(1));
  CHECK(jb.pop(out) == R::Packet);
  CHECK(jb.pop(out) == R::Packet);
  CHECK(jb.pop(out) == R::Empty);  // govornik zastao
  CHECK(jb.buffering());
  jb.push(2, p(2));
  CHECK(jb.pop(out) == R::Empty);  // ceka opet 2 paketa
  jb.push(3, p(3));
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(2));
}

TEST(nastavak_poslije_duge_tisine) {
  // Govornik je pricao, pa sutio, pa nastavio. Posto klijent povecava seq
  // samo za poslane pakete, nema "rupe" i nista se ne broji kao izgubljeno.
  JitterBuffer jb(2);
  std::string out;
  for (int i = 0; i < 4; i++) jb.push(static_cast<uint16_t>(i), p(i));
  for (int i = 0; i < 4; i++) CHECK(jb.pop(out) == R::Packet);
  for (int i = 0; i < 50; i++) CHECK(jb.pop(out) == R::Empty);
  jb.push(4, p(4));
  jb.push(5, p(5));
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(4));
  CHECK_EQ(jb.stats().lost, 0u);
}

TEST(velika_rupa_se_preskace) {
  // Ako je rupa veca od kapaciteta bafera, ne vracamo stotine "Lost" rezultata.
  JitterBuffer jb(1, 10);
  std::string out;
  jb.push(0, p(0));
  CHECK(jb.pop(out) == R::Packet);
  jb.push(500, p(500));
  REQUIRE(jb.pop(out) == R::Packet);
  CHECK_EQ(out, p(500));
}

int main() { return testing::runAllTests(); }
