// Every packet has a mark, a version and a type, the number its sender drew when it opened its port, and that of who it is
// for. What each console is (its MAC, its name, its group) goes to the others whenever it changes until they say they know,
// and once a second.
//
// Everyone in the network hears those numbers. So a console is believed at an address only once it has said back from there the
// word it was told there, and packets are taken from such addresses alone.
//
// PDP is packets, as on the console: larger ones go in parts. PTP is a stream of blocks that arrive whole and in order.
#include "mesh.h"

#include "common.h"
#include "net.h"
#include "peers.h"

#include "Common/Crypto/sha256.h"
#include "Core/HLE/proAdhocServer.h"
#include "ext/aemu_postoffice/adhocctl/client/adhocctl.h"
#include "ext/aemu_postoffice/client/postoffice_client.h"

#include <arpa/inet.h>
#include <signal.h>
#include <sys/random.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

namespace pogue::mesh {

namespace {

using net::Address;
using net::Reader;
using net::Writer;
using Bytes = std::vector<uint8_t>;
using Mac = std::array<uint8_t, 6>;
using Group = std::array<uint8_t, 8>;
using Product = std::array<char, PRODUCT_CODE_LENGTH>;

constexpr uint32_t MARK = 0x41505350; // PSPA
constexpr uint8_t VERSION = 2;
enum Type : uint8_t { HELLO, PDP, PTP_CONNECT, PTP_ACCEPT, PTP_REFUSE, PTP_DATA, PTP_ACK, TYPES };

// Milliseconds
constexpr uint64_t GONE = 15'000;       // nothing heard for that long
constexpr uint64_t HELLO_EVERY = 1000, AGAIN = 60;
constexpr uint64_t SILENT = 3 * HELLO_EVERY; // no longer there, if something better is
constexpr uint64_t SETTLE = 300;        // two that make the same group at the same moment agree on whose it is
constexpr uint64_t FIRST_LOOK = 1200;   // a scan right after the port was opened waits for answers that long
constexpr uint64_t CONNECT_FOR = 5000, REFUSED_AFTER = 1000;
constexpr uint64_t PARTS_FOR = 1000, LINGER = 5000, MATCH = 30'000;

constexpr size_t PART = 1160;           // bytes in one packet, which then fits through a VPN
constexpr size_t MOST_PEERS = 64, MOST_PARTIAL = 16, MOST_CONNECTIONS = 512, MOST_WAITING = 16, MOST_WAYS = 8;
constexpr int MOST_ANSWERS = 2000;      // to greetings of those that aren't believed, in a second
constexpr size_t PDP_BUFFER = 256 * 1024, PDP_PACKETS = 1024, PTP_BUFFER = 256 * 1024;
constexpr uint32_t WINDOW = 256;        // packets
constexpr int AT_ONCE = 1024;           // packets that are looked at before anyone else gets a turn

uint64_t Now()
{
  timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return uint64_t(now.tv_sec) * 1000 + uint64_t(now.tv_nsec) / 1'000'000 + 1;
}

uint64_t Random()
{
  uint64_t value = 0;
  while (getrandom(&value, sizeof value, 0) != sizeof value || !value) {}
  return value;
}

struct Partial
{
  uint16_t from, to;
  uint64_t since;
  size_t size, got = 0;
  std::vector<bool> have;
  Bytes data;
};

struct Way // to a console, where it was believed
{
  Address at;
  uint64_t word;              // what it wants to hear back there
  uint64_t heard;
};

struct Peer
{
  Mac mac{};
  uint32_t id = 0;            // for the game's side
  std::string nickname;
  bool grouped = false, settled = false;
  Group group{};
  Mac leader{};
  uint64_t joined = 0;        // its group, by our clock
  uint32_t state = 0;         // the number of what we know of it
  uint32_t knows = 0;         // and of what it knows of us
  std::vector<Way> ways;
  Address at{};               // the one of them that is used
  uint64_t heard = 0, told = 0;
  std::map<uint16_t, Partial> partial;
};

struct Packet
{
  Mac from;
  int port;
  Bytes data;
};

struct Pdp
{
  int port;
  std::deque<Packet> arrived;
  size_t bytes = 0;
};

enum : uint8_t { END_OF_BLOCK = 1, END_OF_ALL = 2 };

struct Segment
{
  uint32_t number;
  uint8_t flags;
  Bytes data;
  uint64_t sent = 0;
  int times = 0;
  bool arrived = false;
};

struct Connection
{
  uint64_t peer;
  uint32_t id = 0, other = 0; // our number for it, and theirs
  Mac mac{};
  int port = 0, their_port = 0;
  enum { CONNECTING, WAITING, OPEN, DEAD } state = CONNECTING;
  bool refused = false;
  bool let_go = false;        // the game has closed it
  uint64_t let_go_at = 0, asked = 0;

  std::deque<Segment> out;
  size_t out_bytes = 0;
  uint32_t next = 0;          // number for the next segment
  uint32_t room = 32;         // what they have room for
  double window = 32, trip = 60, varies = 20;

  uint32_t expected = 0;
  std::map<uint32_t, std::pair<uint8_t, Bytes>> early;
  Bytes block;
  std::deque<Bytes> blocks;
  size_t in_bytes = 0;
  bool ended = false;         // they have closed it, and all they sent is here
  bool was_full = false;
};
using ConnectionP = std::shared_ptr<Connection>;

struct Listener
{
  int port;
  std::deque<ConnectionP> waiting;
};

struct Session // sceNetAdhocctl
{
  std::string nickname;
  Product product{};
  bool grouped = false, settled = false;
  Group group{};
  Mac leader{};
  uint64_t joined = 0;
  uint64_t scan = 0; // when it is answered; 0: none
  std::map<uint64_t, uint32_t> members; // that the game was told of
  std::deque<adhocctl_event> events;
};

std::mutex s_lock;
std::condition_variable s_changed;
std::thread s_thread;
std::atomic<bool> s_stop;
std::string s_names;          // lan_peers
uint64_t s_together;
bool s_open, s_warned;
uint64_t s_me;                // our number
std::array<uint64_t, 4> s_secret; // that nobody else hears
uint64_t s_opened, s_greeted, s_broadcast, s_answered;
int s_answers;
uint32_t s_state = 1;
uint16_t s_packet;
Mac s_mac{};
std::unique_ptr<Session> s_session;
std::map<uint64_t, Peer> s_peers; // our own number is one of them, for a game that calls itself
std::map<uint64_t, uint64_t> s_left; // those that said goodbye, and when: a number is never used again
std::map<int, Pdp*> s_pdp;
std::map<int, Listener*> s_listeners;
std::map<uint32_t, ConnectionP> s_connections;
std::atomic<uint64_t> s_last_sent, s_last_got;
struct { uint64_t pdp_out, pdp_in, ptp_out, ptp_in, again, lost; } s_count;

std::string Text(const Mac& mac)
{
  char text[18];
  std::snprintf(text, sizeof text, "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return text;
}

template <size_t N> void Put(Writer& out, const std::array<uint8_t, N>& bytes) { out.data.insert(out.data.end(), bytes.begin(), bytes.end()); }
template <typename T> T GetBytes(Reader& in)
{
  T bytes;
  for (auto& each : bytes) each = in.Get<uint8_t>();
  return bytes;
}

Writer Start(Type type, uint64_t to)
{
  Writer out;
  out.Put(MARK).Put(VERSION).Put(uint8_t(type)).Put(s_me).Put(to);
  return out;
}

// ---- who is there

enum : uint8_t { GROUPED = 1, SETTLED = 2, LEAVING = 4 };

Way* WayTo(Peer& peer, const Address& at)
{
  const auto it = std::find_if(peer.ways.begin(), peer.ways.end(), [&](const Way& way) { return net::Same(way.at, at); });
  return it == peer.ways.end() ? nullptr : &*it;
}

// Only who gets the messages for that address can know it
uint64_t Word(const Address& at, uint64_t number)
{
  // (The words are heard by others: what they are made from can't be worked out from them)
  const uint64_t about[] = {s_secret[0], s_secret[1], s_secret[2], s_secret[3], at.sin_addr.s_addr, at.sin_port, number};
  sha256_context context;
  uint8_t digest[32];
  sha256_starts(&context);
  sha256_update(&context, reinterpret_cast<const uint8_t*>(about), sizeof about);
  sha256_finish(&context, digest);
  uint64_t word;
  std::memcpy(&word, digest, sizeof word);
  return word;
}

// `word` is what it is to say back, and `back` what it wanted to hear
Bytes Hello(uint64_t to, const Peer* peer, uint64_t word, uint64_t back, bool leaving = false)
{
  static const Session nobody;
  const Session& me = s_session ? *s_session : nobody;
  Writer out = Start(HELLO, to);
  out.Put(word).Put(back).Put(s_together).Put(s_state).Put(peer ? peer->state : 0);
  out.Put(uint8_t((me.grouped ? GROUPED : 0) | (me.settled ? SETTLED : 0) | (leaving ? LEAVING : 0)));
  Put(out, s_mac);
  for (const char c : me.product) out.Put(uint8_t(c));
  Put(out, me.group);
  Put(out, me.leader);
  out.Put(uint32_t(me.grouped ? Now() - me.joined : 0));
  out.Put(uint8_t(me.nickname.size()));
  out.data.insert(out.data.end(), me.nickname.begin(), me.nickname.end());
  return out.data;
}

void Tell(uint64_t number, Peer& peer, bool leaving = false)
{
  if (number == s_me) return;
  peer.told = Now();
  const Way* way = WayTo(peer, peer.at);
  net::Send(peer.at, Hello(number, &peer, Word(peer.at, number), way ? way->word : 0, leaving));
}

void TellAll()
{
  ++s_state;
  for (auto& [number, peer] : s_peers) Tell(number, peer);
}

bool InMyGroup(const Peer& peer) { return s_session && s_session->grouped && peer.grouped && peer.group == s_session->group; }

adhocctl_event& Event(int type)
{
  adhocctl_event event{};
  event.type = type;
  s_session->events.push_back(event);
  return s_session->events.back();
}

void TellOfLeader()
{
  std::memcpy(Event(ADHOCCTL_CLIENT_EVENT_LEADER_MAC).leader_mac.mac, s_session->leader.data(), 6);
}

// What the game knows of its group follows what we know
void UpdateMembers()
{
  if (!s_session || !s_session->grouped || !s_session->settled) return;
  Session& me = *s_session;
  for (auto it = me.members.begin(); it != me.members.end();)
  {
    const auto peer = s_peers.find(it->first);
    if (peer != s_peers.end() && InMyGroup(peer->second))
    {
      ++it;
      continue;
    }
    Event(ADHOCCTL_CLIENT_EVENT_DISCONNECT).disconnect.id = it->second;
    Log("ad hoc: one left the group");
    it = me.members.erase(it);
  }
  // The newest first, as games expect it of those that were there before
  std::vector<std::pair<uint64_t, const Peer*>> fresh;
  for (const auto& [number, peer] : s_peers)
    if (InMyGroup(peer) && !me.members.count(number)) fresh.emplace_back(number, &peer);
  std::sort(fresh.begin(), fresh.end(), [](const auto& a, const auto& b) {
    return a.second->joined != b.second->joined ? a.second->joined > b.second->joined : a.second->mac > b.second->mac;
  });
  for (const auto& [number, peer] : fresh)
  {
    me.members[number] = peer->id;
    adhocctl_event_connect& event = Event(ADHOCCTL_CLIENT_EVENT_CONNECT).connect;
    std::memcpy(event.mac, peer->mac.data(), 6);
    event.id = peer->id;
    peer->nickname.copy(event.nickname, sizeof event.nickname - 1);
    Log("ad hoc: %s is in the group", Text(peer->mac).c_str());
  }
}

void Settle()
{
  if (!s_session || !s_session->grouped || s_session->settled) return;
  Session& me = *s_session;
  const Peer* first = nullptr;
  Mac lowest = s_mac;
  for (const auto& [number, peer] : s_peers)
  {
    if (!InMyGroup(peer)) continue;
    if (peer.settled && (!first || peer.joined < first->joined)) first = &peer;
    lowest = std::min(lowest, peer.mac);
  }
  if (!first && Now() - me.joined < SETTLE) return;
  me.leader = first ? first->leader : lowest;
  me.settled = true;
  UpdateMembers();
  TellOfLeader();
  TellAll();
}

void AnswerScan()
{
  if (!s_session || !s_session->scan || Now() < s_session->scan) return;
  s_session->scan = 0;
  std::map<Group, const Peer*> groups;
  for (const auto& [number, peer] : s_peers)
  {
    if (!peer.grouped) continue;
    const Peer*& known = groups[peer.group];
    if (!known || (peer.settled && !known->settled) || (peer.settled == known->settled && peer.joined < known->joined)) known = &peer;
  }
  for (const auto& [group, peer] : groups)
  {
    adhocctl_event_scan& event = Event(ADHOCCTL_CLIENT_EVENT_SCAN).scan;
    std::memcpy(event.group_name, group.data(), 8);
    std::memcpy(event.leader_mac, (peer->settled ? peer->leader : peer->mac).data(), 6);
  }
  Event(ADHOCCTL_CLIENT_EVENT_SCAN_COMPLETE);
}

void Kill(Connection& connection)
{
  connection.state = Connection::DEAD;
  connection.out.clear();
  connection.out_bytes = 0;
  s_changed.notify_all();
}

void Forget(uint64_t number)
{
  for (auto& [id, connection] : s_connections)
    if (connection->peer == number) Kill(*connection);
  s_peers.erase(number);
  UpdateMembers();
}

void GotHello(uint64_t from, bool for_me, const Address& at, Reader& in)
{
  if (from == s_me || !s_session) return;
  const uint64_t word = in.Get<uint64_t>(), back = in.Get<uint64_t>();
  const uint64_t together = in.Get<uint64_t>(), now = Now();
  const uint32_t state = in.Get<uint32_t>(), knows = in.Get<uint32_t>();
  const uint8_t flags = in.Get<uint8_t>();
  const Mac mac = GetBytes<Mac>(in);
  const Product product = GetBytes<Product>(in);
  const Group group = GetBytes<Group>(in);
  const Mac leader = GetBytes<Mac>(in);
  const uint32_t age = in.Get<uint32_t>();
  const size_t length = in.Get<uint8_t>();
  if (!in.Good() || length != in.Left() || length > 127) return;
  if (together != s_together || (mac[0] & 1) || mac == Mac{} || mac == s_mac) return;
  auto it = s_peers.find(from);
  if (!for_me || back != Word(at, from))
  {
    // It is told what to say. (A greeting to all goes on for ever, also to those that know each other)
    const bool strange = !s_left.count(from) && !(flags & LEAVING) && (it == s_peers.end() ? product == s_session->product : !WayTo(it->second, at));
    if ((strange || (for_me && word)) && ++s_answers <= MOST_ANSWERS) net::Send(at, Hello(from, it == s_peers.end() ? nullptr : &it->second, Word(at, from), word));
    return;
  }
  if (flags & LEAVING)
  {
    if (it == s_peers.end()) return;
    Log("ad hoc: %s is gone", Text(it->second.mac).c_str());
    Forget(from);
    if (s_left.size() < 256) s_left[from] = now;
    return;
  }
  if (s_left.count(from)) return; // sent before the goodbye, and overtaken by it
  // (One that has left the console's network menu says no game; it stays for the connections it still has)
  if (product != s_session->product && !(product == Product{} && it != s_peers.end())) return;
  bool is_new = false;
  if (it == s_peers.end())
  {
    // It started again, and its goodbye was lost. One that is still there keeps its place
    for (auto old = s_peers.begin(); old != s_peers.end(); ++old)
      if (old->second.mac == mac && old->first != s_me)
      {
        if (now - old->second.heard <= SILENT) return;
        Forget(old->first);
        break;
      }
    if (s_peers.size() > MOST_PEERS) return;
    it = s_peers.emplace(from, Peer{}).first;
    it->second.at = at;
    it->second.mac = mac;
    // Different for each MAC there is likely to be, and like an address in a network at home
    it->second.id = htonl(0x0A000000 | uint32_t(mac[3]) << 16 | uint32_t(mac[4]) << 8 | mac[5]);
    // Two whose MACs end alike
    while (std::any_of(s_peers.begin(), s_peers.end(), [&](const auto& other) { return other.first != from && other.second.id == it->second.id; }))
      it->second.id = htonl(0x0A000000 | uint32_t(Random() & 0xFFFFFF));
    is_new = true;
    Log("ad hoc: found %s at %s", Text(mac).c_str(), net::Text(at).c_str());
  }
  Peer& peer = it->second;
  if (peer.mac != mac) return;
  if (Way* way = WayTo(peer, at)) way->word = word;
  else
  {
    if (peer.ways.size() >= MOST_WAYS)
      peer.ways.erase(std::min_element(peer.ways.begin(), peer.ways.end(), [&](const Way& a, const Way& b) {
        return std::pair(net::Same(a.at, peer.at), a.heard) < std::pair(net::Same(b.at, peer.at), b.heard);
      }));
    peer.ways.push_back({at, word, now});
  }
  peer.knows = knows;
  if (is_new || int32_t(state - peer.state) > 0)
  {
    peer.state = state;
    peer.grouped = flags & GROUPED;
    peer.settled = flags & SETTLED;
    peer.group = group;
    peer.leader = leader;
    peer.joined = now - std::min<uint64_t>(age, now);
    peer.nickname.assign(reinterpret_cast<const char*>(in.Rest()), length);
  }
  if (is_new || (int32_t(state - peer.state) >= 0 && peer.told + AGAIN / 2 < now && knows != s_state)) Tell(from, peer);
  Settle();
  UpdateMembers();
}

// ---- PDP

void GotPdp(const Peer& peer, uint16_t from, uint16_t to, Bytes&& data)
{
  s_last_got = Now();
  ++s_count.pdp_in;
  const auto it = s_pdp.find(to);
  if (it == s_pdp.end()) return;
  Pdp& pdp = *it->second;
  if (pdp.bytes + data.size() > PDP_BUFFER || pdp.arrived.size() >= PDP_PACKETS)
  {
    ++s_count.lost;
    return;
  }
  pdp.bytes += data.size();
  pdp.arrived.push_back({peer.mac, from, std::move(data)});
}

void GotPdpPart(Peer& peer, Reader& in)
{
  const uint16_t number = in.Get<uint16_t>(), from = in.Get<uint16_t>(), to = in.Get<uint16_t>(), size = in.Get<uint16_t>(), at = in.Get<uint16_t>();
  if (!in.Good() || size > AEMU_POSTOFFICE_PDP_BLOCK_MAX) return;
  const size_t offset = size_t(at) * PART;
  if (offset > size || in.Left() != std::min<size_t>(PART, size - offset) || (at && !in.Left())) return;
  if (size <= PART)
  {
    GotPdp(peer, from, to, Bytes(in.Rest(), in.Rest() + in.Left()));
    return;
  }
  const uint64_t now = Now();
  for (auto it = peer.partial.begin(); it != peer.partial.end();) it = now - it->second.since > PARTS_FOR ? peer.partial.erase(it) : std::next(it);
  auto it = peer.partial.find(number);
  if (it == peer.partial.end())
  {
    if (peer.partial.size() >= MOST_PARTIAL) return;
    it = peer.partial.emplace(number, Partial{from, to, now, size, 0, std::vector<bool>((size + PART - 1) / PART), Bytes(size)}).first;
  }
  Partial& partial = it->second;
  if (partial.from != from || partial.to != to || partial.size != size || partial.have[at]) return;
  partial.have[at] = true;
  partial.got += in.Left();
  std::memcpy(partial.data.data() + offset, in.Rest(), in.Left());
  if (partial.got < size) return;
  Bytes data = std::move(partial.data);
  peer.partial.erase(it);
  GotPdp(peer, from, to, std::move(data));
}

// ---- PTP

uint32_t Room(const Connection& connection)
{
  return connection.in_bytes >= PTP_BUFFER ? 0 : std::min<uint32_t>(WINDOW, uint32_t((PTP_BUFFER - connection.in_bytes) / PART));
}

void SendTo(uint64_t number, const Writer& out)
{
  if (const auto it = s_peers.find(number); it != s_peers.end()) net::Send(it->second.at, out.data);
}

void SendAck(Connection& connection)
{
  uint64_t have = 0;
  for (const auto& [number, segment] : connection.early)
    if (const uint32_t after = number - connection.expected - 1; after < 64) have |= uint64_t(1) << after;
  const uint32_t room = Room(connection);
  connection.was_full = room < 16;
  Writer out = Start(PTP_ACK, connection.peer);
  out.Put(connection.other).Put(connection.expected).Put(have).Put(uint16_t(room));
  SendTo(connection.peer, out);
}

void SendSegment(Connection& connection, Segment& segment)
{
  Writer out = Start(PTP_DATA, connection.peer);
  out.Put(connection.other).Put(connection.id).Put(segment.number).Put(segment.flags);
  out.data.insert(out.data.end(), segment.data.begin(), segment.data.end());
  if (segment.times++) ++s_count.again;
  segment.sent = Now();
  SendTo(connection.peer, out);
}

void Push(Connection& connection)
{
  if (connection.state != Connection::OPEN) return;
  const uint64_t now = Now();
  const uint32_t most = std::max<uint32_t>(1, std::min<uint32_t>(uint32_t(connection.window), connection.room));
  const double wait = std::clamp(connection.trip + 4 * connection.varies + 10, 30.0, 1000.0);
  uint32_t under_way = 0;
  bool slower = false;
  int later = 0; // that arrived after the one looked at
  for (const Segment& segment : connection.out) later += segment.arrived;
  for (Segment& segment : connection.out)
  {
    if (segment.arrived)
    {
      --later;
      continue;
    }
    if (under_way++ >= most) break;
    if (!segment.times) SendSegment(connection, segment);
    else if (double(now - segment.sent) > std::min(wait * (1 << std::min(segment.times - 1, 5)), 1000.0)) SendSegment(connection, segment), slower = true;
    else if (later >= 3 && double(now - segment.sent) > connection.trip) SendSegment(connection, segment);
  }
  if (slower) connection.window = std::max(connection.window / 2, 8.0);
}

void Ask(const Connection& connection)
{
  Writer out = Start(PTP_CONNECT, connection.peer);
  out.Put(connection.id).Put(uint16_t(connection.port)).Put(uint16_t(connection.their_port));
  SendTo(connection.peer, out);
}

void Accept(const Connection& connection)
{
  Writer out = Start(PTP_ACCEPT, connection.peer);
  out.Put(connection.other).Put(connection.id);
  SendTo(connection.peer, out);
}

void Refuse(uint64_t peer, uint32_t other)
{
  Writer out = Start(PTP_REFUSE, peer);
  out.Put(other);
  SendTo(peer, out);
}

ConnectionP NewConnection(uint64_t peer, const Mac& mac, int port, int their_port)
{
  if (s_connections.size() >= MOST_CONNECTIONS) return {};
  const auto connection = std::make_shared<Connection>();
  connection->peer = peer;
  connection->mac = mac;
  connection->port = port;
  connection->their_port = their_port;
  do connection->id = uint32_t(Random());
  while (!connection->id || s_connections.count(connection->id));
  s_connections[connection->id] = connection;
  return connection;
}

void GotConnect(uint64_t from, const Peer& peer, Reader& in)
{
  const uint32_t other = in.Get<uint32_t>();
  const int their_port = in.Get<uint16_t>(), port = in.Get<uint16_t>();
  if (!in.Good() || !other) return;
  for (const auto& [id, connection] : s_connections)
    if (connection->peer == from && connection->other == other && connection->state != Connection::CONNECTING)
    {
      if (connection->state == Connection::OPEN) Accept(*connection);
      return;
    }
  const auto it = s_listeners.find(port);
  if (it == s_listeners.end()) return Refuse(from, other);
  if (it->second->waiting.size() >= MOST_WAITING) return;
  const ConnectionP connection = NewConnection(from, peer.mac, port, their_port);
  if (!connection) return;
  connection->other = other;
  connection->state = Connection::WAITING;
  it->second->waiting.push_back(connection);
}

void GotData(Connection& connection, Reader& in)
{
  const uint32_t other = in.Get<uint32_t>(), number = in.Get<uint32_t>();
  const uint8_t flags = in.Get<uint8_t>();
  if (!in.Good() || other != connection.other || in.Left() > PART || connection.state != Connection::OPEN) return;
  s_last_got = Now();
  ++s_count.ptp_in;
  // The next one has to get in also when those after it have filled the buffer, but not without end: one that sends more than it was
  // told there is room for has to send it again
  const uint32_t after = number - connection.expected;
  if (after < WINDOW && !connection.ended && connection.in_bytes < (after == 0 ? 4 : 2) * PTP_BUFFER &&
      connection.early.emplace(number, std::pair(flags, Bytes(in.Rest(), in.Rest() + in.Left()))).second)
    connection.in_bytes += in.Left();
  for (auto it = connection.early.find(connection.expected); it != connection.early.end(); it = connection.early.find(connection.expected))
  {
    auto& [what, data] = it->second;
    connection.block.insert(connection.block.end(), data.begin(), data.end());
    if (connection.let_go || connection.block.size() > AEMU_POSTOFFICE_PTP_BLOCK_MAX)
    {
      connection.in_bytes -= std::min(connection.in_bytes, connection.block.size());
      connection.block.clear();
    }
    if (what & END_OF_BLOCK && !connection.block.empty()) connection.blocks.push_back(std::move(connection.block)), connection.block.clear();
    connection.ended |= bool(what & END_OF_ALL);
    connection.early.erase(it);
    ++connection.expected;
  }
  SendAck(connection);
}

void GotAck(Connection& connection, Reader& in)
{
  const uint32_t expected = in.Get<uint32_t>();
  const uint64_t have = in.Get<uint64_t>();
  const uint16_t room = in.Get<uint16_t>();
  if (!in.Good() || connection.state != Connection::OPEN || int32_t(expected - connection.next) > 0) return;
  const uint64_t now = Now();
  const auto arrived = [&](const Segment& segment) {
    connection.window = std::min(connection.window + 1, double(WINDOW));
    if (segment.times != 1) return; // which of them it was can't be told
    const double took = double(now - segment.sent);
    connection.varies += (std::abs(took - connection.trip) - connection.varies) / 4;
    connection.trip += (took - connection.trip) / 8;
  };
  connection.room = room;
  while (!connection.out.empty() && int32_t(expected - connection.out.front().number) > 0)
  {
    Segment& segment = connection.out.front();
    if (!segment.arrived) arrived(segment);
    connection.out_bytes -= segment.data.size();
    connection.out.pop_front();
  }
  for (Segment& segment : connection.out)
    if (const uint32_t after = segment.number - expected - 1; after < 64 && have >> after & 1 && !segment.arrived && segment.times) arrived(segment), segment.arrived = true;
  Push(connection);
}

bool Queue(Connection& connection, const uint8_t* data, size_t size, uint8_t last)
{
  size_t at = 0;
  do
  {
    const size_t part = std::min(PART, size - at);
    Segment segment{};
    segment.number = connection.next++;
    segment.data.assign(data + at, data + at + part);
    at += part;
    segment.flags = at == size ? last : 0;
    connection.out_bytes += part;
    connection.out.push_back(std::move(segment));
  } while (at < size);
  Push(connection);
  return true;
}

// ---- the port

void Got(const Bytes& packet, const Address& at)
{
  Reader in(packet);
  if (in.Get<uint32_t>() != MARK) return;
  const uint8_t version = in.Get<uint8_t>();
  if (version != VERSION)
  {
    if (!s_warned) Log("warning ad hoc: %s has another version of this program", net::Text(at).c_str());
    s_warned = true;
    return;
  }
  const uint8_t type = in.Get<uint8_t>();
  const uint64_t from = in.Get<uint64_t>(), to = in.Get<uint64_t>();
  if (!in.Good() || !from || (to && to != s_me)) return;
  if (type == HELLO) GotHello(from, to, at, in);
  if (!to) return;
  const auto it = s_peers.find(from);
  if (it == s_peers.end()) return;
  Peer& peer = it->second;
  const uint64_t now = Now();
  Way* way = WayTo(peer, at);
  if (!way) return;
  peer.heard = way->heard = now;
  // The nearest of the ways to it, or the one that still works
  if (!net::Same(at, peer.at))
    if (const Way* used = WayTo(peer, peer.at); !used || now - used->heard > SILENT || net::Nearness(at) > net::Nearness(peer.at))
    {
      Log("ad hoc: %s is now at %s", Text(peer.mac).c_str(), net::Text(at).c_str());
      peer.at = at;
    }
  if (type == HELLO || type >= TYPES) return;
  if (type == PDP) return GotPdpPart(peer, in);
  if (type == PTP_CONNECT) return GotConnect(from, peer, in);
  const uint32_t id = in.Get<uint32_t>();
  const auto found = s_connections.find(id);
  if (found == s_connections.end() || found->second->peer != from)
  {
    // The other side has to hear that it is gone
    const uint32_t other = in.Get<uint32_t>();
    if (type == PTP_DATA && in.Good()) Refuse(from, other);
    return;
  }
  Connection& connection = *found->second;
  if (type == PTP_ACCEPT)
  {
    const uint32_t other = in.Get<uint32_t>();
    if (!in.Good() || connection.state != Connection::CONNECTING) return;
    connection.other = other;
    connection.state = Connection::OPEN;
    s_changed.notify_all();
  }
  else if (type == PTP_REFUSE)
  {
    // The listener may only be about to be there
    if (connection.state != Connection::CONNECTING) Kill(connection);
    else connection.refused = true, s_changed.notify_all();
  }
  else if (type == PTP_DATA) GotData(connection, in);
  else if (type == PTP_ACK) GotAck(connection, in);
}

void Tick()
{
  const uint64_t now = Now();
  if (now - s_answered >= 1000) s_answered = now, s_answers = 0;
  // Often at first, so that a scan finds everyone
  const bool early = now - s_opened < 3000;
  if (s_session && now - s_greeted >= 100)
  {
    s_greeted = now;
    const bool broadcast = now - s_broadcast >= (early ? 250 : HELLO_EVERY);
    if (broadcast) s_broadcast = now;
    net::SendToAll(Hello(0, nullptr, 0, 0), broadcast, s_peers.size() > 1);
  }
  for (auto it = s_peers.begin(); it != s_peers.end();)
  {
    auto& [number, peer] = *it++;
    if (number == s_me) continue;
    if (now - peer.heard > GONE)
    {
      Log("ad hoc: nothing more from %s", Text(peer.mac).c_str());
      Forget(number);
      continue;
    }
    if (now - peer.told >= (peer.knows == s_state ? HELLO_EVERY : AGAIN)) Tell(number, peer);
  }
  std::erase_if(s_left, [&](const auto& each) { return now - each.second > GONE; });
  Settle();
  AnswerScan();
  for (auto it = s_connections.begin(); it != s_connections.end();)
  {
    Connection& connection = *it->second;
    if (connection.state == Connection::CONNECTING && now - connection.asked >= 100) connection.asked = now, Ask(connection);
    Push(connection);
    const bool finished = connection.state == Connection::DEAD || connection.out.empty() || now - connection.let_go_at > LINGER;
    // (A while longer, as the last acknowledgement may be lost)
    const bool quiet = connection.state == Connection::DEAD || now - connection.let_go_at > LINGER || (connection.ended && now - connection.let_go_at > 1000);
    if (connection.let_go && finished && quiet) it = s_connections.erase(it);
    else ++it;
  }
}

// No stream has anything to send again, no group is being agreed on, and all know all of us. (What comes in ends the wait anyway)
bool Quiet()
{
  return s_connections.empty() && !(s_session && (s_session->scan || (s_session->grouped && !s_session->settled))) &&
         std::all_of(s_peers.begin(), s_peers.end(), [](const auto& each) { return each.first == s_me || each.second.knows == s_state; });
}

void Run()
{
  Bytes packet;
  Address from;
  int wait = 5;
  while (!s_stop)
  {
    net::Wait(wait);
    const std::lock_guard<std::mutex> lock(s_lock);
    for (int i = 0; i < AT_ONCE && net::Receive(&packet, &from); ++i) Got(packet, from);
    Tick();
    wait = Quiet() ? 20 : 5;
  }
}

// With s_lock
bool Open()
{
  if (s_open) return true;
  if (!net::Open(s_names)) return false;
  s_me = Random();
  for (uint64_t& part : s_secret) part = Random();
  s_opened = Now();
  s_greeted = s_broadcast = 0;
  s_count = {};
  Peer self;
  self.at = net::Self();
  self.ways.push_back({self.at, 0, 0});
  s_peers[s_me] = self;
  s_open = true;
  s_stop = false;
  // The kernel's signals are for the main thread
  sigset_t all, before;
  sigfillset(&all);
  for (const int crash : {SIGSEGV, SIGBUS, SIGABRT, SIGFPE, SIGILL}) sigdelset(&all, crash);
  pthread_sigmask(SIG_SETMASK, &all, &before);
  s_thread = std::thread(Run);
  pthread_sigmask(SIG_SETMASK, &before, nullptr);
  return true;
}

// Once the game uses none of it any more
void CloseIfUnused(bool always = false)
{
  {
    const std::lock_guard<std::mutex> lock(s_lock);
    if (!s_open || (!always && (s_session || !s_pdp.empty() || !s_listeners.empty() ||
        std::any_of(s_connections.begin(), s_connections.end(), [](const auto& each) { return !each.second->let_go; })))) return;
    for (int i = 0; i < 2; ++i)
      for (auto& [number, peer] : s_peers) Tell(number, peer, true);
    s_open = false;
    s_stop = true;
  }
  s_thread.join();
  const std::lock_guard<std::mutex> lock(s_lock);
  net::Close();
  for (auto& [id, connection] : s_connections) Kill(*connection);
  s_connections.clear();
  s_peers.clear();
  s_left.clear();
  Log("ad hoc: port closed");
}

uint64_t PeerWith(const Mac& mac)
{
  if (mac == s_mac) return s_me;
  for (const auto& [number, peer] : s_peers)
    if (peer.mac == mac && number != s_me) return number;
  return 0;
}

Mac ToMac(const char* mac)
{
  Mac out;
  std::memcpy(out.data(), mac, 6);
  return out;
}

struct Socket
{
  ConnectionP connection;
};

} // namespace

void Prepare(const std::string& peers)
{
  s_names = peers;
  // Copies started together, for the parts of one screen, are for each other alone. They are in one group of processes
  const char* parent = std::getenv("POGUE_WINDOW_PARENT");
  if (!parent || !*parent) return;
  std::string computer;
  std::getline(std::ifstream("/proc/sys/kernel/random/boot_id"), computer);
  s_together = 0xCBF29CE484222325;
  for (const char c : computer + " " + std::to_string(getpgrp())) s_together = (s_together ^ uint8_t(c)) * 0x100000001B3;
  s_together |= 1;
}

bool InMatch()
{
  const uint64_t now = Now(), sent = s_last_sent, got = s_last_got;
  return sent && got && now - std::min(now, sent) < MATCH && now - std::min(now, got) < MATCH;
}

void Close() { CloseIfUnused(true); }

void Report()
{
  const std::lock_guard<std::mutex> lock(s_lock);
  Log("ad hoc: PDP %llu out, %llu in, %llu without room; PTP %llu out, %llu in, %llu again; %d others, %d in the group", (unsigned long long)s_count.pdp_out,
      (unsigned long long)s_count.pdp_in, (unsigned long long)s_count.lost, (unsigned long long)s_count.ptp_out, (unsigned long long)s_count.ptp_in,
      (unsigned long long)s_count.again, s_open ? int(s_peers.size()) - 1 : 0, s_session ? int(s_session->members.size()) : 0);
}

} // namespace pogue::mesh

// ---- what PPSSPP calls

using namespace pogue::mesh;
using pogue::Log;
using Lock = std::lock_guard<std::mutex>;

int init_aemu_postoffice(bool) { return 0; }
int pump_enet_aemu_postoffice() { return 1; }
void set_close_delay_aemu_postoffice(int) {}
void deinit_aemu_postoffice() { CloseIfUnused(); }

void* pdp_create_v4(const aemu_postoffice_sock_addr*, const char* mac, int port, bool, bool, aemu_postoffice_abort, void*, int* state)
{
  const Lock lock(s_lock);
  s_mac = ToMac(mac);
  port &= 0xFFFF;
  *state = AEMU_POSTOFFICE_CLIENT_SESSION_NETWORK;
  if (s_pdp.count(port) || !Open()) return nullptr;
  *state = AEMU_POSTOFFICE_CLIENT_OK;
  return s_pdp[port] = new Pdp{port, {}, 0};
}

void pdp_delete(void* socket)
{
  {
    const Lock lock(s_lock);
    Pdp* pdp = static_cast<Pdp*>(socket);
    s_pdp.erase(pdp->port);
    delete pdp;
  }
  CloseIfUnused();
}

int pdp_send(void* socket, const char* mac, int port, const char* data, int size, bool)
{
  if (size < 0 || size > AEMU_POSTOFFICE_PDP_BLOCK_MAX) return AEMU_POSTOFFICE_CLIENT_OUT_OF_MEMORY;
  const Lock lock(s_lock);
  const uint64_t number = PeerWith(ToMac(mac));
  if (!number) return AEMU_POSTOFFICE_CLIENT_OK; // into the air
  ++s_packet;
  for (size_t at = 0; !at || at * PART < size_t(size); ++at)
  {
    Writer out = Start(PDP, number);
    out.Put(s_packet).Put(uint16_t(static_cast<Pdp*>(socket)->port)).Put(uint16_t(port)).Put(uint16_t(size)).Put(uint16_t(at));
    out.data.insert(out.data.end(), data + at * PART, data + std::min(size_t(size), (at + 1) * PART));
    SendTo(number, out);
  }
  if (number != s_me) s_last_sent = Now();
  ++s_count.pdp_out;
  return AEMU_POSTOFFICE_CLIENT_OK;
}

int pdp_recv(void* socket, char* mac, int* port, char* data, int* size, bool)
{
  const Lock lock(s_lock);
  Pdp& pdp = *static_cast<Pdp*>(socket);
  if (pdp.arrived.empty()) return AEMU_POSTOFFICE_CLIENT_SESSION_WOULD_BLOCK;
  const Packet packet = std::move(pdp.arrived.front());
  pdp.arrived.pop_front();
  pdp.bytes -= packet.data.size();
  const bool fits = packet.data.size() <= size_t(*size);
  if (fits) *size = int(packet.data.size());
  std::memcpy(data, packet.data.data(), size_t(*size));
  std::memcpy(mac, packet.from.data(), 6);
  *port = packet.port;
  return fits ? AEMU_POSTOFFICE_CLIENT_OK : AEMU_POSTOFFICE_CLIENT_SESSION_DATA_TRUNC;
}

int pdp_peek_next_size(void* socket)
{
  const Lock lock(s_lock);
  const Pdp& pdp = *static_cast<Pdp*>(socket);
  return pdp.arrived.empty() ? AEMU_POSTOFFICE_CLIENT_SESSION_WOULD_BLOCK : int(pdp.arrived.front().data.size());
}

int pdp_buffered_data_size(void* socket)
{
  const Lock lock(s_lock);
  return int(static_cast<Pdp*>(socket)->bytes);
}

int pdp_send_buf_not_full(void*) { return 1; }
bool pdp_is_dead(void*) { return false; }

void* ptp_listen_v4(const aemu_postoffice_sock_addr*, const char* mac, int port, bool, aemu_postoffice_abort, void*, int* state)
{
  const Lock lock(s_lock);
  s_mac = ToMac(mac);
  port &= 0xFFFF;
  *state = AEMU_POSTOFFICE_CLIENT_SESSION_NETWORK;
  if (s_listeners.count(port) || !Open()) return nullptr;
  *state = AEMU_POSTOFFICE_CLIENT_OK;
  return s_listeners[port] = new Listener{port, {}};
}

void* ptp_accept(void* handle, char* mac, int* port, bool, bool, aemu_postoffice_abort, void*, int* state)
{
  const Lock lock(s_lock);
  Listener& listener = *static_cast<Listener*>(handle);
  while (!listener.waiting.empty())
  {
    const ConnectionP connection = listener.waiting.front();
    listener.waiting.pop_front();
    if (connection->state != Connection::WAITING)
    {
      connection->let_go = true;
      continue;
    }
    connection->state = Connection::OPEN;
    Accept(*connection);
    std::memcpy(mac, connection->mac.data(), 6);
    *port = connection->their_port;
    *state = AEMU_POSTOFFICE_CLIENT_OK;
    return new Socket{connection};
  }
  *state = AEMU_POSTOFFICE_CLIENT_SESSION_WOULD_BLOCK;
  return nullptr;
}

void* ptp_connect_v4(const aemu_postoffice_sock_addr*, const char* mac, int port, const char* to_mac, int to_port, bool, bool, aemu_postoffice_abort abort, void* user, int* state)
{
  std::unique_lock<std::mutex> lock(s_lock);
  s_mac = ToMac(mac);
  *state = AEMU_POSTOFFICE_CLIENT_SESSION_NETWORK;
  if (!Open()) return nullptr;
  const uint64_t start = Now();
  const Mac to = ToMac(to_mac);
  ConnectionP connection;
  for (;;)
  {
    const uint64_t waited = Now() - start;
    if (!connection)
      if (const uint64_t number = PeerWith(to)) connection = NewConnection(number, to, port & 0xFFFF, to_port & 0xFFFF);
    if (connection && connection->state == Connection::OPEN)
    {
      *state = AEMU_POSTOFFICE_CLIENT_OK;
      return new Socket{connection};
    }
    if (connection && connection->state == Connection::CONNECTING && !connection->asked) connection->asked = Now(), Ask(*connection);
    if (!s_open || (connection && connection->state == Connection::DEAD) || waited > CONNECT_FOR || (connection && connection->refused && waited > REFUSED_AFTER) ||
        (abort && abort(user)))
      break;
    s_changed.wait_for(lock, std::chrono::milliseconds(20));
  }
  if (connection) Kill(*connection), connection->let_go = true;
  *state = AEMU_POSTOFFICE_CLIENT_SESSION_NETWORK;
  return nullptr;
}

int ptp_send(void* socket, const char* data, int size, bool)
{
  const Lock lock(s_lock);
  Connection& connection = *static_cast<Socket*>(socket)->connection;
  if (connection.state != Connection::OPEN || connection.ended) return AEMU_POSTOFFICE_CLIENT_SESSION_DEAD;
  if (size <= 0) return AEMU_POSTOFFICE_CLIENT_OK;
  if (connection.out_bytes >= PTP_BUFFER) return AEMU_POSTOFFICE_CLIENT_SESSION_WOULD_BLOCK;
  Queue(connection, reinterpret_cast<const uint8_t*>(data), size_t(size), END_OF_BLOCK);
  if (connection.peer != s_me) s_last_sent = Now();
  ++s_count.ptp_out;
  return AEMU_POSTOFFICE_CLIENT_OK;
}

int ptp_recv(void* socket, char* data, int* size, bool)
{
  const Lock lock(s_lock);
  Connection& connection = *static_cast<Socket*>(socket)->connection;
  if (connection.blocks.empty())
    return connection.ended || connection.state != Connection::OPEN ? AEMU_POSTOFFICE_CLIENT_SESSION_DEAD : AEMU_POSTOFFICE_CLIENT_SESSION_WOULD_BLOCK;
  const Bytes block = std::move(connection.blocks.front());
  connection.blocks.pop_front();
  connection.in_bytes -= std::min(connection.in_bytes, block.size());
  const bool fits = block.size() <= size_t(*size);
  if (fits) *size = int(block.size());
  std::memcpy(data, block.data(), size_t(*size));
  if (connection.was_full && connection.state == Connection::OPEN && Room(connection) >= 32) SendAck(connection);
  return fits ? AEMU_POSTOFFICE_CLIENT_OK : AEMU_POSTOFFICE_CLIENT_SESSION_DATA_TRUNC;
}

void ptp_close(void* handle)
{
  Socket* socket = static_cast<Socket*>(handle);
  {
    const Lock lock(s_lock);
    Connection& connection = *socket->connection;
    if (connection.state == Connection::OPEN) Queue(connection, nullptr, 0, END_OF_ALL);
    connection.let_go = true;
    connection.let_go_at = Now();
    connection.blocks.clear();
    connection.in_bytes = 0;
  }
  delete socket;
  CloseIfUnused();
}

void ptp_listen_close(void* handle)
{
  Listener* listener = static_cast<Listener*>(handle);
  {
    const Lock lock(s_lock);
    s_listeners.erase(listener->port);
    for (const ConnectionP& connection : listener->waiting)
    {
      Refuse(connection->peer, connection->other);
      Kill(*connection);
      connection->let_go = true;
    }
  }
  delete listener;
  CloseIfUnused();
}

int ptp_peek_next_size(void* socket)
{
  const Lock lock(s_lock);
  const Connection& connection = *static_cast<Socket*>(socket)->connection;
  if (!connection.blocks.empty()) return int(connection.blocks.front().size());
  return connection.ended || connection.state != Connection::OPEN ? AEMU_POSTOFFICE_CLIENT_SESSION_DEAD : AEMU_POSTOFFICE_CLIENT_SESSION_WOULD_BLOCK;
}

int ptp_send_buf_not_full(void* socket)
{
  const Lock lock(s_lock);
  return static_cast<Socket*>(socket)->connection->out_bytes < PTP_BUFFER;
}

int ptp_listen_has_request(void* listener)
{
  const Lock lock(s_lock);
  return !static_cast<Listener*>(listener)->waiting.empty();
}

bool ptp_is_dead(void* socket)
{
  const Lock lock(s_lock);
  const Connection& connection = *static_cast<Socket*>(socket)->connection;
  return connection.ended || connection.state != Connection::OPEN;
}

bool ptp_listen_is_dead(void*) { return false; }

void* create_adhocctl_v1_session_v4(const adhocctl_addr_v4*, const adhocctl_addr_v4*, const char* product, const char* nickname, const char* mac, bool, bool (*)(void*), void*)
{
  const Lock lock(s_lock);
  s_mac = ToMac(mac);
  if (s_session || !Open()) return nullptr;
  s_session = std::make_unique<Session>();
  s_session->nickname.assign(nickname, strnlen(nickname, 127));
  std::string code(product, strnlen(product, PRODUCT_CODE_LENGTH));
  code.resize(PRODUCT_CODE_LENGTH);
  std::memcpy(s_session->product.data(), AdhocCrosslink(code.c_str()), PRODUCT_CODE_LENGTH);
  s_opened = Now();
  s_greeted = s_broadcast = 0;
  TellAll();
  Log("ad hoc: this is %s, %s", Text(s_mac).c_str(), code.c_str());
  return s_session.get();
}

void destroy_adhocctl_session(void*)
{
  {
    const Lock lock(s_lock);
    s_session.reset();
    if (s_open) TellAll();
  }
  CloseIfUnused();
}

adhocctl_call_status adhocctl_get_event(void*, adhocctl_event* event)
{
  const Lock lock(s_lock);
  event->type = ADHOCCTL_CLIENT_EVENT_WOULD_BLOCK;
  if (!s_session || s_session->events.empty()) return ADHOCCTL_CALL_WOULDBLOCK;
  *event = s_session->events.front();
  s_session->events.pop_front();
  return ADHOCCTL_CALL_SUCCESS;
}

adhocctl_call_status adhocctl_ping(void*) { return ADHOCCTL_CALL_SUCCESS; }

static void Leave()
{
  Session& me = *s_session;
  if (!me.grouped) return;
  // The game's side counts one answer for each group it asked for
  if (!me.settled) me.leader = s_mac, TellOfLeader();
  me.grouped = me.settled = false;
  me.members.clear();
}

adhocctl_call_status adhocctl_connect(void*, const char* group)
{
  const Lock lock(s_lock);
  if (!s_session) return ADHOCCTL_CALL_ERROR;
  Leave();
  Session& me = *s_session;
  std::memcpy(me.group.data(), group, me.group.size());
  me.grouped = true;
  me.joined = Now();
  Log("ad hoc: in a group");
  TellAll();
  Settle();
  return ADHOCCTL_CALL_SUCCESS;
}

adhocctl_call_status adhocctl_disconnect(void*)
{
  const Lock lock(s_lock);
  if (!s_session) return ADHOCCTL_CALL_ERROR;
  Leave();
  TellAll();
  return ADHOCCTL_CALL_SUCCESS;
}

adhocctl_call_status adhocctl_scan(void*)
{
  const Lock lock(s_lock);
  if (!s_session) return ADHOCCTL_CALL_ERROR;
  s_broadcast = 0;
  s_session->scan = std::max(Now() + 100, s_opened + FIRST_LOOK);
  return ADHOCCTL_CALL_SUCCESS;
}

adhocctl_call_status adhocctl_chat(void*, const char*) { return ADHOCCTL_CALL_SUCCESS; }
