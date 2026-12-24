#!/usr/bin/env python3
"""Sends the copies of ppsspp-pogue on this computer what they shouldn't trust: stranger.py SECONDS. Noise; what they send, cut short,
lengthened, with bytes changed, or as it was but from elsewhere; one's greeting to the other as if it were its own, at once when
that comes, and so many consoles that aren't there that no place is left; and a few consoles that greet as they should and then send what no console does."""
import random
import select
import signal
import socket
import sys
import time

FIRST, PORTS = 47710, 8
# of a greeting: who it is from, who it is for, the word to say back, the one said back, the number of what is known of the other
FROM, TO, WORD, BACK, STATE, KNOWS, FLAGS, MAC = slice(6, 14), slice(14, 22), slice(22, 30), slice(30, 38), slice(46, 50), slice(50, 54), 54, slice(55, 61)
random.seed(1)
signal.signal(signal.SIGTERM, lambda *_: globals().update(until=0))
until = time.monotonic() + float(sys.argv[1])
mine = None
for port in range(FIRST + PORTS - 1, FIRST - 1, -1):  # where greetings go to
    try:
        mine = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        mine.bind(("", port))
        break
    except OSError:
        mine = None
mine.setblocking(False)


class Console:
    """Greets, says back what it was told, and so is believed"""

    def __init__(self, number):
        self.socket = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.socket.bind(("127.0.0.1", 0))
        self.socket.setblocking(False)
        self.id, self.mac = random.randbytes(8), bytes((2, 1, 1, 1, 1, number))
        self.words, self.believed = {}, False

    def listen(self):
        try:
            while True:
                data, at = self.socket.recvfrom(4096)
                if len(data) > 61 and data[5] == 0 and data[TO] == self.id:
                    self.words[at[1]] = data[WORD]
                    self.believed |= data[KNOWS] == b"\7\0\0\0"
                    heard.append(data)
                    del heard[:-50]
        except OSError:
            pass

    def greet(self, to):
        if to in greetings:
            data = bytearray(greetings[to])
            data[TO], data[FROM], data[WORD], data[BACK] = data[FROM], self.id, b"\1" * 8, self.words.get(to, bytes(8))
            data[STATE], data[KNOWS], data[FLAGS], data[MAC] = b"\7\0\0\0", bytes(4), 0, self.mac  # in no group
            self.send(data, to)

    def disturb(self, to):
        if to in greetings:
            kind = random.randrange(8)
            data = greetings[to][:5] + bytes((kind,)) + self.id + greetings[to][FROM]
            if kind == 0:
                data = bytearray(data + bytes(8) + self.words.get(to, bytes(8)) + greetings[to][38:])
                data[STATE], data[MAC] = random.randbytes(4), self.mac
                for _ in range(random.randrange(1, 6)):
                    data[random.randrange(61, len(data))] = random.randrange(256)
                data[FLAGS] = 0
            elif kind == 1:  # parts of a packet
                size = random.choice((0, 100, 1160, 1161, 3000, 65535))
                data += b"".join(n.to_bytes(2, "little") for n in (random.randrange(20), 9, random.randrange(40000, 65536), size, random.randrange(4)))
                data += bytes(random.choice((0, 100, 680, 1160)))
            else:
                data += random.randbytes(random.randrange(60))
            self.send(data, to)

    def send(self, data, to):
        try:
            self.socket.sendto(data, ("127.0.0.1", to))
        except OSError:
            pass


def pretend(to):
    """to be each of the others"""
    for other, greeting in greetings.items():
        if other != to:
            mine.sendto(greeting, ("127.0.0.1", to))
            mine.sendto(greeting[:14] + greetings[to][FROM] + greeting[22:], ("127.0.0.1", to))


heard, greetings, sent, turn = [], {}, 0, 0
consoles = [Console(number) for number in range(3)]
while time.monotonic() < until:
    try:
        while True:
            data, at = mine.recvfrom(4096)
            if at[1] in range(FIRST, FIRST + PORTS - 1) and len(data) > 61:
                if data[5] == 0:
                    greetings[at[1]] = data
                    pretend(at[1])
                heard = (heard + [data])[-50:]
    except OSError:
        pass
    turn += 1
    for console in consoles:
        console.listen()
        for to in list(greetings):
            if turn % 50 == 0:
                console.greet(to)
            elif turn % 5 == 0:
                console.disturb(to)
    if turn % 25 == 0:
        for to in greetings:
            for greeting in greetings.values():
                for _ in range(40):
                    mine.sendto(greeting[:6] + random.randbytes(8) + greeting[14:], ("127.0.0.1", to))
            pretend(to)
    for to in range(FIRST, FIRST + PORTS - 1):
        kind = random.randrange(6)
        if kind == 0 or not heard:
            data = random.randbytes(random.randrange(1500))
        else:
            data = bytearray(random.choice(heard))
            if kind == 1:
                data = data[:random.randrange(len(data) + 1)]
            elif kind == 2:
                data += random.randbytes(random.randrange(1200))
            elif kind == 3:  # another console, of any stage and size
                data[6:14] = random.randbytes(8)
                for _ in range(random.randrange(4)):
                    data[random.randrange(14, len(data))] = random.randrange(256)
            elif kind == 4:  # any kind of message from the one that was heard
                data[5] = random.randrange(8)
                for _ in range(random.randrange(8)):
                    data[random.randrange(14, len(data))] = random.randrange(256)
        try:
            mine.sendto(data, ("127.0.0.1", to))
            sent += 1
        except OSError:
            pass
    select.select([mine], [], [], 0.004)
print(sent, "sent,", len(heard), "greetings heard,", sum(console.believed for console in consoles), "believed")
