#pragma once

#include <Arduino.h>

#define MAX_FRAME_SIZE  176   // +4 for transport codes (region scoping)

class BaseSerialInterface {
protected:
  BaseSerialInterface() { }

public:
  virtual void enable() = 0;
  virtual void disable() = 0;
  virtual bool isEnabled() const = 0;

  virtual bool isConnected() const = 0;
  virtual void loop() {};
  // Returns true when a BLE companion app is connected. Default delegates to
  // isConnected(); MultiSerialInterface asks its Bluetooth interfaces only.
  virtual bool isBLEConnected() const { return isConnected(); }
  // True when a companion app is actually connected over *any* transport
  // (BLE bonded or a host holding the USB-CDC port open). Distinct from
  // isConnected(), which a USB serial port reports true even with nothing on
  // the other end (it can't tell). Used for app-connected UI (Auto buzzer
  // mute, message-wake). Default = isConnected().
  virtual bool isClientConnected() const { return isConnected(); }

  // For a loop that sleeps between passes: frames waiting to be read or sent.
  // An interface that can't tell says true (poll it often).
  virtual bool hasPendingFrames() const { return true; }

  virtual bool isWriteBusy() const = 0;
  // Several links at once (MultiSerialInterface): the one a reply goes back to,
  // the link the last command came in on. A single link has nothing to choose.
  virtual int replyTarget() const { return -1; }
  virtual void setReplyTarget(int target) { }
  // Each link on its own (a protocol extension a host turns on for its link
  // only): how many slots, whether one is the Bluetooth link and has a host
  // connected, and a frame to that link alone. A single link has none of
  // this: what needs it stays off.
  virtual int linkCount() const { return 0; }
  virtual bool linkIsBLE(int link) const { return false; }
  virtual bool linkConnected(int link) const { return false; }
  // How many times a host has connected (to this interface, or to that link):
  // a drop and a reconnect between two looks show as a new count. 0 where
  // there is no connect event.
  virtual uint32_t connectCount() const { return 0; }
  virtual uint32_t linkConnectCount(int link) const { return 0; }
  virtual size_t writeFrameTo(int link, const uint8_t src[], size_t len) { return 0; }
  virtual size_t writeFrame(const uint8_t src[], size_t len) = 0;
  virtual size_t checkRecvFrame(uint8_t dest[]) = 0;
};
