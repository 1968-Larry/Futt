#include "peers.h"

#include <stdio.h>
#include <string.h>

#include "../hw_config.h"
#include "app.h"
#include "device.h"
#include "display_link.h"
#include "dyn_array.h"
#include "logging.h"
#include "settings_hooks.h"
#include "settings_table.h"
#include "text_format.h"

static DynArray<PeerInfo> gPeers;
static bool gFullWarned = false;

bool peersInit(int capacity) {
  return gPeers.resize(capacity);
}

static PeerInfo* findOrAdd(const uint8_t* mac) {
  for (int i = 0; i < gPeers.count(); i++) {
    if (macEquals(gPeers[i].mac, mac)) return &gPeers[i];
  }
  PeerInfo fresh;
  memset(&fresh, 0, sizeof(fresh));
  memcpy(fresh.mac, mac, 6);
  if (!gPeers.append(fresh)) {
    if (!gFullWarned) {
      gFullWarned = true;
      logMsg(LogCat::Peer, "WARNING: peer table full (MAXPEERS=%d) - new unit ignored",
             gPeers.capacity());
    }
    return nullptr;
  }
  return &gPeers[gPeers.count() - 1];
}

PeerInfo* peersNoteSeen(const uint8_t* mac, uint32_t nowMs) {
  PeerInfo* p = findOrAdd(mac);
  if (p == nullptr) return nullptr;
  if (!p->online) {
    char text[13];
    macToStr(mac, text);
    logMsg(LogCat::Peer, "Node %s %s", text,
           p->everSeen ? "RECONNECTED (online again)" : "CONNECTED (online)");
    if (isMaster()) displayPushPeerStatus(mac, true, p->batteryMv);
  }
  p->online = true;
  p->everSeen = true;
  p->lastSeenMs = nowMs;
  return p;
}

SeqVerdict peersCheckSeq(PeerInfo* peer, uint16_t seq) {
  if (peer == nullptr) return SeqVerdict::First;  // untracked: never block processing
  uint16_t missing = 0;
  SeqVerdict v = seqClassify(&peer->seq, seq, &missing);
  char mac[13];
  macToStr(peer->mac, mac);
  if (v == SeqVerdict::Gap) {
    logMsg(LogCat::Radio, "%u frame(s) from %s missing before seq=%u (lost, or the unit restarted)",
           missing, mac, seq);
  } else if (v == SeqVerdict::Restarted) {
    logMsg(LogCat::Radio, "%s restarted its frame counter (seq=%u) - probably rebooted", mac, seq);
  }
  return v;
}

void peersNoteInfo(PeerInfo* peer, const SyncReplyBody& reply) {
  if (peer == nullptr) return;
  bool fwChanged = !peer->hasInfo || peer->fw[0] != reply.fwMajor || peer->fw[1] != reply.fwMinor ||
                   peer->fw[2] != reply.fwPatch;
  peer->hasInfo = true;
  peer->role = reply.role <= (uint8_t)Role::Finish ? (Role)reply.role : Role::Start;
  peer->fw[0] = reply.fwMajor;
  peer->fw[1] = reply.fwMinor;
  peer->fw[2] = reply.fwPatch;
  peer->configHash = reply.configHash;
  // Tell the display when the battery is first known or crosses the
  // low mark (both ways).
  bool wasLow = peer->batteryMv > 0 && peer->batteryMv < hwcfg::kBatteryLowMv;
  bool isLow = reply.batteryMv > 0 && reply.batteryMv < hwcfg::kBatteryLowMv;
  bool firstBattery = peer->batteryMv == 0 && reply.batteryMv > 0;
  peer->batteryMv = reply.batteryMv;
  if (isMaster() && (firstBattery || wasLow != isLow)) {
    displayPushPeerStatus(peer->mac, peer->online, peer->batteryMv);
    if (isLow && !wasLow) {
      char low[13];
      macToStr(peer->mac, low);
      logMsg(LogCat::Peer, "WARNING: node %s battery low (%u mV)", low, reply.batteryMv);
    }
  }
  if (fwChanged) {
    char mac[13];
    macToStr(peer->mac, mac);
    logMsg(LogCat::Peer, "Node %s is %s running firmware %u.%u.%u", mac, roleName(peer->role),
           reply.fwMajor, reply.fwMinor, reply.fwPatch);
  }
}

void peersTick(uint32_t nowMs) {
  for (int i = 0; i < gPeers.count(); i++) {
    PeerInfo& p = gPeers[i];
    if (!p.online || (uint32_t)(nowMs - p.lastSeenMs) <= cfg.peerTimeoutMs) continue;
    p.online = false;
    // A long silence often means the unit rebooted, so its next sequence
    // number must not be judged against the old one.
    p.seq.valid = false;
    char mac[13];
    macToStr(p.mac, mac);
    logMsg(LogCat::Peer, "Node %s is now OFFLINE (no contact for %lu ms)", mac,
           (unsigned long)(nowMs - p.lastSeenMs));
    if (isMaster()) displayPushPeerStatus(p.mac, false, p.batteryMv);
  }
}

int peersCount() {
  return gPeers.count();
}

const PeerInfo& peersAt(int index) {
  return gPeers[index];
}

int peersOnlineCount() {
  int n = 0;
  for (int i = 0; i < gPeers.count(); i++) {
    if (gPeers[i].online) n++;
  }
  return n;
}

bool peersMasterOnline() {
  if (!gDevice.masterKnown) return false;
  for (int i = 0; i < gPeers.count(); i++) {
    if (macEquals(gPeers[i].mac, gDevice.masterMac)) return gPeers[i].online;
  }
  return false;
}

bool hookMaxPeers(uint32_t raw, char* err, size_t errLen) {
  if ((int)raw < gPeers.count()) {
    appRequestRestartAfterAck();  // the new size is applied after a restart
    return true;
  }
  if (!gPeers.resize((int)raw)) {
    snprintf(err, errLen, "out of memory");
    return false;
  }
  return true;
}
