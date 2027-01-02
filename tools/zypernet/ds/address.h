// SPDX-License-Identifier: GPL-3.0-or-later
// Two DS in one room whose firmware gives them the same address.
//
// A save can be tied to the DS that it was made on: Pokemon stops its events
// for a day when the address in the firmware is another one. So the game in a
// match always finds the address that it has alone. Two handhelds without a
// firmware dump have the same one there, and so have two with the same dump.
//
// On the air the one that joins a game then needs an address of its own, and
// the one that holds the game gives it. The holder's own address goes through
// untouched both ways, as its beacon is how a game knows it: Pokemon's Wonder
// Card is encrypted with the address of the DS that sends it, and read with
// the address in the beacon.
//
// Only the handheld that came to the room has this, for what it sends and for
// what it hears. Nothing in a record says so, and the other one needs no
// change. Two DS with two addresses keep them, as on the real air.
#pragma once

#include "core/io/wifi_transport.h"
#include <cstring>

namespace ds::net {
class OwnAddress final : public io::MpTransport {
  io::MpTransport& air_;
  u8 own_[6]{}, joined_[6]{};

  static constexpr int Head = 12, To = Head + 4, From = Head + 10;   // the DS's header, then receiver and sender
  static bool is(const u8* a, const u8* b) { return !std::memcmp(a, b, 6); }

  // The same for a frame on its way out and on its way in
  void pass(u8* f, int len) const {
    if (len < From + 6) return;
    if (is(f + To, joined_)) std::memcpy(f + To, own_, 6);
    else if (is(f + To, own_) && is(f + From, own_)) std::memcpy(f + From, joined_, 6);
  }
  struct Copy {
    u8 data[2048];
    const u8* frame;
    Copy(const OwnAddress& a, const u8* f, int len) : frame(f) {
      if (!f || len <= 0 || len > int(sizeof data)) return;   // the radio says no to those
      std::memcpy(data, f, len);
      a.pass(data, len);
      frame = data;
    }
  };
  int heard(u8* f, int len) const {
    if (len > 0) pass(f, len);
    return len;
  }

public:
  explicit OwnAddress(io::MpTransport& air) : air_(air) {}
  // `mac`: the firmware's. The other one has the same maker, and no generated
  // firmware has it.
  void set(const u8* mac) {
    std::memcpy(own_, mac, 6);
    std::memcpy(joined_, mac, 3);
    joined_[3] = 0x5a; joined_[4] = 0x4e; joined_[5] = 0x01;
  }

  void begin() override { air_.begin(); }
  void end() override { air_.end(); }
  int send_packet(const u8* f, int len, u64 at) override { return air_.send_packet(Copy(*this, f, len).frame, len, at); }
  int send_cmd(const u8* f, int len, u64 at) override { return air_.send_cmd(Copy(*this, f, len).frame, len, at); }
  int send_ack(const u8* f, int len, u64 at) override { return air_.send_ack(Copy(*this, f, len).frame, len, at); }
  int send_reply(const u8* f, int len, u64 at, u16 aid) override { return air_.send_reply(Copy(*this, f, len).frame, len, at, aid); }
  int recv_packet(u8* f, u64* at) override { return heard(f, air_.recv_packet(f, at)); }
  int recv_host_packet(u8* f, u64* at) override { return heard(f, air_.recv_host_packet(f, at)); }
  int peek_host_packet(u8* f, u64* at) override { return heard(f, air_.peek_host_packet(f, at)); }
  u16 recv_replies(u8* out, u64 at, u16 mask) override {
    const u16 got = air_.recv_replies(out, at, mask);
    for (int aid = 1; aid < 16; ++aid) if (got & (1u << aid)) pass(out + (aid - 1) * 1024, 1024);
    return got;
  }
};
} // namespace ds::net
