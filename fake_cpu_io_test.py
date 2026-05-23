import socket
import struct
import sys
import time

MSG_HANDSHAKE_CPU = 0
MSG_OK = 6

MSG_IO_SLEEP = 8
MSG_IO_STDIN = 9
MSG_IO_STDOUT = 10

PID = 0
CPU_ID = 99

def u32(x):
    return struct.pack("<I", x)

def send_packet(sock, code, payload):
    sock.sendall(u32(code))
    sock.sendall(u32(len(payload)))
    sock.sendall(payload)

def drain_scheduler_assignment(sock):
    time.sleep(1)
    sock.setblocking(False)
    try:
        data = sock.recv(1024)
        if data:
            print(f"Drained {len(data)} bytes from scheduler assignment.")
    except BlockingIOError:
        pass
    finally:
        sock.setblocking(True)

if len(sys.argv) < 2:
    print("Usage:")
    print("  python3 fake_cpu_io_test.py SLEEP 1000")
    print("  python3 fake_cpu_io_test.py STDOUT 11")
    print("  python3 fake_cpu_io_test.py STDIN 5")
    sys.exit(1)

test = sys.argv[1].upper()
value = int(sys.argv[2]) if len(sys.argv) >= 3 else 1000

sock = socket.create_connection(("127.0.0.1", 8002))

sock.sendall(u32(MSG_HANDSHAKE_CPU))
respuesta = sock.recv(4)
print("Handshake response:", struct.unpack("<I", respuesta)[0])

sock.sendall(u32(CPU_ID))

drain_scheduler_assignment(sock)

if test == "SLEEP":
    payload = u32(PID) + u32(value)
    sock.sendall(u32(MSG_IO_SLEEP))
    send_packet(sock, MSG_IO_SLEEP, payload)
    print(f"Sent SLEEP syscall for PID {PID}, {value} ms.")

elif test == "STDOUT":
    payload = u32(PID) + u32(0) + u32(value)
    sock.sendall(u32(MSG_IO_STDOUT))
    send_packet(sock, MSG_IO_STDOUT, payload)
    print(f"Sent STDOUT syscall for PID {PID}, size {value}.")

elif test == "STDIN":
    payload = u32(PID) + u32(0) + u32(value)
    sock.sendall(u32(MSG_IO_STDIN))
    send_packet(sock, MSG_IO_STDIN, payload)
    print(f"Sent STDIN syscall for PID {PID}, size {value}.")

else:
    print("Unknown test.")
    sys.exit(1)

time.sleep(5)
sock.close()
