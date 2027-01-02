// SPDX-License-Identifier: GPL-3.0-only
// Exercise the DSperate callbacks in both directions without a network.
#include "address.h"
#include "radio.h"
#include <cstdio>
#include <cstdlib>
#include <memory>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "DS radio line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

using ds::net::ZyperRadio;
using Clock = std::chrono::steady_clock;
static constexpr auto Now = std::chrono::microseconds(0);
static constexpr auto Long = std::chrono::seconds(5);

// What the two Wi-Fi engines would say of themselves
static ZyperRadio::Console parent, child;
static unsigned pauses;
static ds::u8 mp[44], data[2048], slots[15 * 1024];
static ds::u64 stamp;

struct Pair {
  int fd[2];
  std::unique_ptr<ZyperRadio> host{new ZyperRadio}, guest{new ZyperRadio};
  Pair() {
    CHECK(socketpair(AF_UNIX, SOCK_SEQPACKET, 0, fd) == 0);
    CHECK(host->attach(fd[0], 0) && guest->attach(fd[1], 1));
    parent = {0, false, true};
    child = {0, true, true};
    host->state = [] { return parent; };
    guest->state = [] { return child; };
    host->pause = guest->pause = [] { ++pauses; };
    pauses = 0;
    std::memset(mp, 0, sizeof mp);
    mp[8] = 0x14; mp[9] = 1; mp[10] = 32; mp[12] = 8;
    mp[36] = 0xbe; mp[37] = 1; mp[38] = 2;     // one client has 446 us to answer
    host->begin(); guest->begin();
    host->pump(); guest->pump();
  }
  ~Pair() { host->close(); guest->close(); }
  bool over(ZyperRadio& r) { return r.wait(Clock::now() + Now); }
};

// Observe the wire without removing the record from its peer.
static void header(int fd, unsigned kind, unsigned id, ds::u64 when, int size = 60) {
  ds::u8 p[16];
  CHECK(recv(fd, p, sizeof p, MSG_PEEK | MSG_DONTWAIT | MSG_TRUNC) == size);
  CHECK(p[2] == 3 && p[3] == kind && p[6] == id);
  ds::u64 t = 0;
  for (int i = 8; i < 16; i++) t = t * 256 + p[i];
  CHECK(t == when);
}

// Each command, answer and ACK has its number, and a stamp that nobody changed.
static void exchange() {
  Pair p;
  auto &host = *p.host, &guest = *p.guest;
  for (int side = 0; side < 2; side++) {
    auto &a = side ? guest : host, &b = side ? host : guest;
    parent.client = !side ? false : true;
    child.client = !side;
    CHECK(a.send_cmd(mp, 44, 40) == 44);
    header(p.fd[!side], 1, 1, 40);
    CHECK(a.holds() && pauses && !p.over(a));
    b.pump();
    CHECK(b.owes() && b.peek_host_packet(data, &stamp) == 44 && stamp == 40 && b.owes());
    CHECK(b.send_reply(mp, 44, 42, 15) == 44 && !b.owes());
    header(p.fd[side], 2, 1, 42);
    CHECK(!b.send_reply(mp, 44, 43, 15));          // one answer each
    CHECK(p.over(a) && !a.holds());
    CHECK(a.recv_replies(slots, 42, 1 << 15) == (1 << 15) && !std::memcmp(slots + 14 * 1024, mp, 44));
    CHECK(a.send_ack(mp, 44, 43) == 44);
    header(p.fd[!side], 3, 1, 43);
    b.pump();
    CHECK(b.recv_host_packet(data, &stamp) == 44 && stamp == 43);
    // An answer with no data ends the hold too, and is a missed slot.
    CHECK(a.send_cmd(mp, 44, 50) == 44);
    b.pump();
    CHECK(b.recv_host_packet(data, &stamp) == 44 && stamp == 50);
    CHECK(!b.send_reply(mp, 44, 52, 16) && !b.send_reply(mp, 1025, 52, 1) && b.owes());
    CHECK(b.send_reply(nullptr, 0, 51, 0) == 0 && !b.owes());
    header(p.fd[side], 2, 2, 51, 16);
    CHECK(p.over(a) && !a.recv_replies(slots, 51, 2));
    CHECK(a.send_ack(mp, 44, 53) == 44);
    b.pump();
    CHECK(b.recv_host_packet(data, &stamp) == 44 && stamp == 53);
  }
}

// The number wraps past zero, and a radio that goes off does not rewind it.
// A late answer to another command never counts.
static void numbers() {
  Pair p;
  auto &host = *p.host, &guest = *p.guest;
  for (unsigned i = 1; i <= 256; i++) {
    CHECK(host.send_cmd(mp, 44, i * 20000) == 44);
    header(p.fd[1], 1, i == 256 ? 1 : i, i * 20000);
    guest.pump();
    CHECK(guest.recv_host_packet(data, &stamp) == 44 && stamp == i * 20000);
    if (i == 100) {
      host.end(); guest.end();
      host.begin(); guest.begin();
      host.pump(); guest.pump();
      CHECK(!guest.send_reply(mp, 44, 1, 1));
      continue;
    }
    mp[40] = static_cast<ds::u8>(i);
    CHECK(guest.send_reply(mp, 44, i * 20000 + 128, 1) == 44);
    CHECK(p.over(host) && host.recv_replies(slots, i * 20000 + 128, 2) == 2 && slots[40] == mp[40]);
  }
  ds::u8 late[60] = {'D', 'S', 3, 2, 1, 0, 77, 1};
  std::memcpy(late + 16, mp, 44);
  CHECK(host.send_cmd(mp, 44, 1) == 44 && !host.accept(late, sizeof late) && host.holds());
  late[6] = 2;
  CHECK(host.accept(late, sizeof late) && !host.holds() && !host.accept(late, sizeof late));
}

// Nobody gives up in a hold. It ends with the record, with the other radio's
// OFF or with the link, and the time of the day does not matter.
static void holds() {
  {
    Pair p;
    auto &host = *p.host, &guest = *p.guest;
    child.clock = 900;
    CHECK(!guest.recv_host_packet(data, &stamp) && guest.holds() && pauses == 1);
    const auto at = Clock::now();
    CHECK(!guest.wait(at + std::chrono::milliseconds(200)) && guest.holds());
    CHECK(Clock::now() - at >= std::chrono::milliseconds(200));
    // The time of a host that says nothing else. Not past it, and never as one.
    parent.clock = 900;
    host.frame();
    header(p.fd[1], 6, 0, 900, 16);
    CHECK(!p.over(guest));
    parent.clock = 901;
    host.frame();
    CHECK(p.over(guest) && !guest.recv_host_packet(data, &stamp) && !guest.holds());
    child.clock = 901;
    CHECK(!guest.recv_host_packet(data, &stamp) && guest.holds());
    guest.frame();
    ds::u8 b[16];
    CHECK(recv(p.fd[0], b, sizeof b, MSG_DONTWAIT) < 0);
    CHECK(host.send_cmd(mp, 44, 1000) == 44 && guest.wait(Clock::now() + Long));
    // This one came long ago for the clock on the wall. The DS still gets it.
    CHECK(!host.wait(Clock::now() + std::chrono::milliseconds(150)));
    child.clock = 1000;
    CHECK(guest.recv_host_packet(data, &stamp) == 44 && guest.send_reply(mp, 44, 1100, 1) == 44);
    CHECK(host.wait(Clock::now() + Long) && host.recv_replies(slots, 1100, 2) == 2);
    CHECK(host.report().find("1 commands, 1.0 a frame and 1 at most; 1 asked, 0 answers with no data") == std::string::npos);
    host.frame();
    CHECK(host.report().find("1 commands, 1.0 a frame and 1 at most; 1 asked, 0 answers with no data") == 0);
  }
  for (int side = 0; side < 2; side++) for (int cut = 0; cut < 2; cut++) {
    Pair p;
    auto &a = side ? *p.guest : *p.host, &b = side ? *p.host : *p.guest;
    child.client = side;
    if (side) CHECK(!a.recv_host_packet(data, &stamp));
    else CHECK(a.send_cmd(mp, 44, 7) == 44);
    CHECK(!p.over(a) && a.holds());
    if (cut) b.close();
    else b.end();
    CHECK(a.wait(Clock::now() + Long) && !a.holds());
    CHECK(a.peek_host_packet(data, &stamp) < 0 && a.recv_host_packet(data, &stamp) < 0 && !a.holds());
    CHECK(a.alive() == !cut);
    // Alone on the air: a command is over at once.
    if (!cut) CHECK(a.send_cmd(mp, 44, 8) == 44 && !a.holds());
  }
}

// A command that the other DS does not hear is answered for it, once.
static void unheard() {
  Pair p;
  auto &host = *p.host, &guest = *p.guest;
  const auto command = [&](ds::u64 at) { CHECK(host.send_cmd(mp, 44, at) == 44 && host.holds()); guest.pump(); };
  const auto missed = [&] { CHECK(p.over(host) && !host.recv_replies(slots, 0, 2) && !guest.owes()); };
  child = {100, false, false};           // it has no host
  command(5000);
  guest.settle();
  missed();
  child = {100, true, false};            // its receiver is off, and it is not time yet
  command(5000);
  guest.settle();
  CHECK(guest.owes() && !p.over(host));
  child.clock = 5000;
  guest.settle();
  missed();
  child = {100, false, true};            // it looks for ordinary frames only
  command(6000);
  CHECK(!guest.recv_packet(data, &stamp));
  missed();
  child = {7000, true, true};            // it took the command and said nothing
  command(7000);
  CHECK(guest.recv_host_packet(data, &stamp) == 44);
  child.clock = 7000 + 352 + 112 + 455;
  guest.settle();
  CHECK(guest.owes() && !p.over(host));
  ++child.clock;
  guest.settle();
  missed();
  CHECK(!guest.send_reply(mp, 44, 8000, 1));
  command(8500);                         // it lost the command and looks for the next one
  child.clock = 8500;
  CHECK(guest.recv_host_packet(data, &stamp) == 44 && guest.owes());
  child.clock = 8600;
  CHECK(guest.recv_host_packet(data, &stamp) == 0 && guest.holds());
  missed();
  command(9000);                         // both at once: who sends hears nothing
  CHECK(guest.send_cmd(mp, 44, 9000) == 44 && guest.holds());
  CHECK(!p.over(host) && p.over(guest) && guest.owes());
  CHECK(guest.recv_host_packet(data, &stamp) == 44 && guest.send_reply(nullptr, 0, 9100, 0) == 0);
  missed();
  // More frames than there is room for: the oldest one goes, with its answer
  command(10000);
  mp[38] = 0;
  for (unsigned i = 0; i < 32; i++) CHECK(host.send_packet(mp, 44, 10001 + i) == 44);
  guest.pump();
  missed();
  for (unsigned i = 0; i < 32; i++) CHECK(guest.recv_host_packet(data, &stamp) == 44 && stamp == 10001 + i);
  // No client in its mask: nobody has to answer, and nobody waits
  CHECK(host.send_cmd(mp, 44, 20000) == 44 && !host.holds());
  guest.pump();
  CHECK(!guest.owes() && guest.recv_host_packet(data, &stamp) == 44 && !guest.owes());
}

// Reject wrong version, source, destination, AID, length and truncated
// records before the DS ever sees them. One valid frame still follows.
static void records() {
  Pair p;
  auto &host = *p.host, &guest = *p.guest;
  child.client = false;
  ds::u8 record[2065] = {'D', 'S', 3, 0, 0, 255};
  std::memcpy(record + 16, mp, 44);
  for (int i : {0, 1, 2, 3, 4, 5, 6, 7, 26}) {
    record[i] ^= 0x80;
    CHECK(send(p.fd[0], record, 60, 0) == 60);
    record[i] ^= 0x80;
  }
  CHECK(send(p.fd[0], record, 14, 0) == 14);
  CHECK(send(p.fd[0], record, sizeof record, 0) == sizeof record);
  for (int kind : {4, 5, 6, 7}) {
    record[3] = static_cast<ds::u8>(kind);
    CHECK(send(p.fd[0], record, kind == 7 ? 16 : 60, 0) > 0);
  }
  CHECK(host.send_packet(mp, 44, 0x123456789abcdef0ull) == 44);
  guest.pump();
  CHECK(!guest.peek_host_packet(data, &stamp));
  CHECK(guest.recv_packet(data, &stamp) == 44 && stamp == 0x123456789abcdef0ull && !std::memcmp(mp, data, 44));
  CHECK(!guest.recv_packet(data, &stamp));
  CHECK(!host.attach(p.fd[0], 0));
}

// Two firmwares with one address, and only the guest's radio knows of it. The
// one that holds the game keeps it on the air, whichever of the two that is,
// and the one that joins has another one there. Each game finds its own.
static void addresses() {
  static const ds::u8 mac[6] = {0, 9, 0xbf, 0x11, 0x22, 0x33}, joined[6] = {0, 9, 0xbf, 0x5a, 0x4e, 1},
                      other[6] = {0, 0x16, 0x56, 0x77, 0x88, 0x99}, all[6] = {255, 255, 255, 255, 255, 255},
                      cmd[6] = {3, 9, 0xbf, 0, 0, 0}, answer[6] = {3, 9, 0xbf, 0, 0, 0x10};
  ds::u8 f[2048] = {};
  const auto set = [&](const ds::u8* to, const ds::u8* from, const ds::u8* third) {
    std::memcpy(f, mp, 44);
    std::memcpy(f + 16, to, 6); std::memcpy(f + 22, from, 6); std::memcpy(f + 28, third, 6);
    std::memcpy(f + 36, mp + 36, 8);
  };
  const auto got = [&](const ds::u8* d, const ds::u8* to, const ds::u8* from, const ds::u8* third) {
    return !std::memcmp(d, mp, 16) && !std::memcmp(d + 16, to, 6) && !std::memcmp(d + 22, from, 6) &&
           !std::memcmp(d + 28, third, 6) && !std::memcmp(d + 34, mp + 34, 10);
  };
  for (int holds = 0; holds < 2; holds++) for (const ds::u8* hosts : {mac, other}) {
    Pair p;
    ds::net::OwnAddress guest(*p.guest);
    guest.set(mac);
    ds::io::MpTransport *radios[2] = {p.host.get(), &guest}, &a = *radios[holds], &b = *radios[!holds];
    ZyperRadio &rawa = holds ? *p.guest : *p.host, &rawb = holds ? *p.host : *p.guest;
    const ds::u8 *held = holds ? mac : hosts, *joins = holds ? hosts : mac, *seen = hosts == mac ? joined : joins;
    parent.client = holds; child.client = !holds;
    const auto packet = [&](ds::io::MpTransport& from, ZyperRadio& raw, ds::io::MpTransport& to) {
      CHECK(from.send_packet(f, 44, 5) == 44);
      raw.pump();
      CHECK(to.recv_packet(data, &stamp) == 44 && stamp == 5);
    };
    set(all, held, held);                 // the beacon, and the answer to it
    packet(a, rawb, b);
    CHECK(got(data, all, held, held));
    set(held, joins, held);
    packet(b, rawa, a);
    CHECK(got(data, held, seen, held));
    set(seen, held, held);
    packet(a, rawb, b);
    CHECK(got(data, joins, held, held));
    set(cmd, held, held);                 // a command, its reply and the ACK
    CHECK(a.send_cmd(f, 44, 40) == 44);
    rawb.pump();
    CHECK(b.recv_host_packet(data, &stamp) == 44 && got(data, cmd, held, held));
    set(held, joins, answer);
    CHECK(b.send_reply(f, 44, 42, 15) == 44 && !std::memcmp(f + 22, joins, 6));
    CHECK(p.over(rawa) && a.recv_replies(slots, 42, 1 << 15) == 1 << 15);
    CHECK(got(slots + 14 * 1024, held, seen, answer));
    set(cmd, held, held);
    CHECK(a.send_ack(f, 44, 43) == 44);
    rawb.pump();
    CHECK(b.recv_host_packet(data, &stamp) == 44 && got(data, cmd, held, held));
    CHECK(a.send_cmd(f, 44, 50) == 44);   // and a reply with no data
    rawb.pump();
    CHECK(b.recv_host_packet(data, &stamp) == 44 && !b.send_reply(nullptr, 0, 51, 0));
    CHECK(p.over(rawa) && !a.recv_replies(slots, 51, 2));
  }
}

int main() {
  exchange();
  numbers();
  holds();
  unheard();
  records();
  addresses();
  std::puts("DS radio: one address for two, both CMD directions, ACK, one answer each, holds and their ends, invalid records and disconnect passed");
}
