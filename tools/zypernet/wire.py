# SPDX-License-Identifier: GPL-3.0-only
"""What is between two ZyperNets on one computer, for the checks that cut it"""
import contextlib
import random
import select
import socket
import threading

HERE = '127.0.0.1'
PORTS = iter(random.sample(range(20000, 32000), 12000))
STARTS = threading.Lock()       # a program that starts has each socket of this one until its exec


def port():
    """Free for both of a program's sockets, below those that a system gives out, and no other case's"""
    for number in PORTS:
        with STARTS, socket.socket() as tcp, socket.socket(type=socket.SOCK_DGRAM) as udp, contextlib.suppress(OSError):
            tcp.bind((HERE, number))
            udp.bind((HERE, number))
            return number


class Wire:
    """From the guest, who asks at `self.port`, to the host at `to`. `cut` has
    what is on it lost and nothing answer there; `mend` is the plug in again. A
    connection from before is never heard of again, by either end."""
    def __init__(self, to):
        self.to, self.port, self.still = to, port(), threading.Event()
        self.still.set()
        self.half = self.up = False
        self.dead, self.made = [], 0
        self.lock = threading.Lock()
        self.mend()

    def mend(self):
        self.door = socket.create_server((HERE, self.port))
        self.asks = socket.socket(type=socket.SOCK_DGRAM)
        self.asks.bind((HERE, self.port))
        self.up = True
        for job in (self.connects, self.answers):
            threading.Thread(target=job, args=(self.door, self.asks), daemon=True).start()

    def connects(self, door, _):
        while True:
            try:
                guest, _ = door.accept()
            except OSError:
                return
            try:
                host = socket.create_connection((HERE, self.to))
                for s in (guest, host):
                    s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            except OSError:     # one of them went already
                guest.close()
                continue
            self.made += 1
            for a, b in ((guest, host), (host, guest)):
                threading.Thread(target=self.carry, args=(a, b, door), daemon=True).start()

    def carry(self, a, b, door):
        try:
            while True:
                data = a.recv(65536)
                self.still.wait()
                with self.lock:
                    if not self.up or door is not self.door:
                        break
                    if self.half and len(data) > 1:
                        b.sendall(data[:len(data) // 2])
                        self.half = False
                        self.drop()
                        break
                if not data:
                    b.shutdown(socket.SHUT_WR)
                    return
                b.sendall(data)
        except OSError:
            # An end that closed with bytes still to read says so in its own way, and the other one hears it
            with contextlib.suppress(OSError):
                if self.up and door is self.door:
                    b.shutdown(socket.SHUT_RDWR)
            return
        self.dead += [a, b]     # open and silent: an end is not told that the way is gone

    def answers(self, _, asks):
        with socket.socket(type=socket.SOCK_DGRAM) as out:
            out.bind((HERE, 0))
            guest = None
            while True:
                try:
                    for s in select.select([asks, out], [], [])[0]:
                        data, at = s.recvfrom(2048)
                        if s is asks:
                            guest = at
                            out.sendto(data, (HERE, self.to))
                        elif guest:
                            asks.sendto(data, guest)
                except (OSError, ValueError):
                    return

    def drop(self):
        self.up = False
        for s in (self.door, self.asks):
            with contextlib.suppress(OSError):
                s.shutdown(socket.SHUT_RDWR)
            s.close()

    def cut(self):
        with self.lock:
            self.drop()
