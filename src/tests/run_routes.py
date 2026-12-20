"""Run a compiled routes.exe against the built relay on loopback only."""
from pathlib import Path
import subprocess, tempfile, time, sys

def main():
    relay, tests = (Path(arg).resolve() for arg in sys.argv[1:])
    with tempfile.TemporaryDirectory() as temp:
        with subprocess.Popen([relay, 'host', '--tcp','36411','--udp','36412','--bind','127.0.0.1',
                               '--bind6','::1','--password-stdin'], stdin=subprocess.PIPE, cwd=temp) as p:
            try:
                p.stdin.write(b'sample-peer-test\n')
                p.stdin.close()
                time.sleep(.65)
                if p.poll() is not None:
                    raise RuntimeError('Loopback relay failed to start')
                subprocess.run([tests],timeout=18,check=True,cwd=temp)
            finally:
                p.terminate()
                p.wait(5)

if __name__ == '__main__':
    main()
