#pragma once
// Minimal MQTT 3.1.1 client packets (QoS 0). Portable, no Arduino
// dependencies; covered by tests/firmware-tests.cpp and tests/mqtt-broker.test.mjs.
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <string>
#include <vector>

namespace mqtt {

using Bytes = std::vector<uint8_t>;

inline void appendString(Bytes &out, const std::string &value) {
  const size_t length = value.size() > 0xFFFF ? 0xFFFF : value.size();
  out.push_back(static_cast<uint8_t>(length >> 8));
  out.push_back(static_cast<uint8_t>(length));
  out.insert(out.end(), value.begin(), value.begin() + length);
}

inline Bytes packet(uint8_t header, const Bytes &body) {
  Bytes out;
  out.reserve(body.size() + 5);
  out.push_back(header);
  size_t length = body.size();
  do {
    uint8_t digit = length % 128;
    length /= 128;
    if (length) digit |= 0x80;
    out.push_back(digit);
  } while (length);
  out.insert(out.end(), body.begin(), body.end());
  return out;
}

// The will message is retained, so the broker keeps "offline" when the clock vanishes.
inline Bytes connectPacket(const std::string &clientId, const std::string &user, const std::string &password,
                           const std::string &willTopic, const std::string &willPayload, uint16_t keepAlive) {
  Bytes body;
  appendString(body, "MQTT");
  body.push_back(4);
  uint8_t flags = 0x02;  // clean session
  if (!willTopic.empty()) flags |= 0x04 | 0x20;
  if (!user.empty()) flags |= 0x80;
  if (!user.empty() && !password.empty()) flags |= 0x40;
  body.push_back(flags);
  body.push_back(static_cast<uint8_t>(keepAlive >> 8));
  body.push_back(static_cast<uint8_t>(keepAlive));
  appendString(body, clientId);
  if (!willTopic.empty()) {
    appendString(body, willTopic);
    appendString(body, willPayload);
  }
  if (flags & 0x80) appendString(body, user);
  if (flags & 0x40) appendString(body, password);
  return packet(0x10, body);
}

inline Bytes publishPacket(const std::string &topic, const std::string &payload, bool retain) {
  Bytes body;
  body.reserve(topic.size() + payload.size() + 2);
  appendString(body, topic);
  body.insert(body.end(), payload.begin(), payload.end());
  return packet(retain ? 0x31 : 0x30, body);
}

inline Bytes subscribePacket(uint16_t id, const std::string &filter) {
  Bytes body;
  body.push_back(static_cast<uint8_t>(id >> 8));
  body.push_back(static_cast<uint8_t>(id));
  appendString(body, filter);
  body.push_back(0);
  return packet(0x82, body);
}

inline Bytes pingPacket() { return packet(0xC0, {}); }
inline Bytes disconnectPacket() { return packet(0xE0, {}); }

enum PacketType : uint8_t { CONNACK = 2, PUBLISH = 3, PUBACK = 4, SUBACK = 9, PINGRESP = 13 };

// Incremental parser. feed() returns true when a complete packet is available.
// Packets above the size limit are skipped, never buffered.
class Parser {
 public:
  explicit Parser(size_t limit = 1024) : limit_(limit) {}

  void reset() { state_ = HEADER; body_.clear(); error_ = false; }
  bool error() const { return error_; }
  uint8_t type() const { return header_ >> 4; }
  const Bytes &body() const { return body_; }

  bool feed(uint8_t byte) {
    if (error_) return false;
    if (state_ == HEADER) {
      header_ = byte;
      length_ = 0;
      shift_ = 0;
      body_.clear();
      state_ = LENGTH;
      return false;
    }
    if (state_ == LENGTH) {
      length_ |= static_cast<uint32_t>(byte & 0x7F) << shift_;
      shift_ += 7;
      if (byte & 0x80) {
        if (shift_ > 21) error_ = true;
        return false;
      }
      received_ = 0;
      if (length_ == 0) {
        state_ = HEADER;
        return true;
      }
      state_ = BODY;
      return false;
    }
    ++received_;
    if (length_ <= limit_) body_.push_back(byte);
    if (received_ < length_) return false;
    state_ = HEADER;
    return length_ <= limit_;
  }

  // Splits a PUBLISH body; QoS 1/2 messages carry a packet id that is skipped.
  bool message(std::string &topic, std::string &payload) const {
    if (type() != PUBLISH || body_.size() < 2) return false;
    const size_t topicLength = (static_cast<size_t>(body_[0]) << 8) | body_[1];
    size_t start = 2 + topicLength;
    if ((header_ >> 1) & 3) start += 2;
    if (start > body_.size()) return false;
    topic.assign(body_.begin() + 2, body_.begin() + 2 + topicLength);
    payload.assign(body_.begin() + start, body_.end());
    return true;
  }

  // CONNACK return code; 0 = accepted.
  uint8_t connectResult() const { return type() == CONNACK && body_.size() == 2 ? body_[1] : 0xFF; }

 private:
  enum State : uint8_t { HEADER, LENGTH, BODY };
  size_t limit_;
  State state_ = HEADER;
  uint8_t header_ = 0;
  uint32_t length_ = 0;
  uint32_t received_ = 0;
  uint8_t shift_ = 0;
  bool error_ = false;
  Bytes body_;
};

}  // namespace mqtt
