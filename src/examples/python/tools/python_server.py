#!/usr/bin/env python2
# -*- coding: utf-8 -*-
from subprocess import Popen, PIPE
from Queue import Queue, Empty
from SocketServer import StreamRequestHandler, TCPServer
from threading import Thread
import sys

class AsyncReader:
    def __init__(self, stream):
        self.stream = stream
        self.queue = Queue()

        def to_queue(stream, queue):
            while True:
                line = stream.readline()
                if line:
                    queue.put(line)
        self.thread = Thread(target=to_queue, args=(self.stream, self.queue))
        self.thread.daemon = True
        self.thread.start()

    def readline(self, timeout=None):
        try:
            return self.queue.get(block=timeout is not None, timeout=timeout)
        except Empty:
            return None


class CmdHandler(StreamRequestHandler):
    def handle(self):
        while True:
            try:
                cmd = self.rfile.readline().rstrip()+'\n'
                self.server.subp.stdin.write(cmd)
                err = self.server.async_stderr.readline(0.1)
                while err:
                    self.wfile.write(err)
                    err = self.server.async_stderr.readline(0.1)
                out = self.server.async_stdout.readline(0.1)
                while out:
                    self.wfile.write(out)
                    out = self.server.async_stdout.readline(0.1)
                if cmd.strip() == 'exit()':
                    self.server.subp.kill()
                    def bye(server):
                        server.shutdown()
                    t = Thread(target=bye, args=[self.server])
                    t.start()
                    return
                self.wfile.write('>>> ')
            except:
                return

if __name__ == "__main__":
    script = ''
    if len(sys.argv) > 1:
        script = sys.argv[1]
    port = 8000
    if len(sys.argv) > 2:
        port = int(sys.argv[2])
    HOST = "localhost"
    server = TCPServer((HOST, port), CmdHandler)
    server.subp = Popen("python -i " + script , shell=True, stdin=PIPE, stdout=PIPE, stderr=PIPE)
    server.async_stdout = AsyncReader(server.subp.stdout)
    server.async_stderr = AsyncReader(server.subp.stderr)
    server.serve_forever()
    server.server_close()
