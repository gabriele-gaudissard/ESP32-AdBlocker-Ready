"""Run the actual DNS forwarding code in the Windows socket simulation harness."""
import argparse,subprocess,os
from pathlib import Path
root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--compiler',required=True);args=parser.parse_args()
if os.name!='nt':parser.error('This socket harness currently targets Windows; updater_host.py is portable.')
src=root/'firmware/ESP32_AdBlocker';build=root/'build/dns_tests';build.mkdir(parents=True,exist_ok=True)
dns=(src/'externalDNS.cpp').read_text(encoding='utf-8').split('/************************ task **************************/')[0]
dns='\n'.join(l for l in dns.splitlines() if not l.startswith('#include'))
tcp=(src/'dnsTCP.h').read_text(encoding='utf-8').replace('#pragma once','')
code=(root/'tests/dns_host_template.cpp').read_text(encoding='utf-8').replace('/* INSERT_ACTUAL_DNS */',dns).replace('/* INSERT_ACTUAL_TCP */',tcp)
p=build/'dns_host.cpp';p.write_text(code,encoding='utf-8');exe=build/'dns_host.exe'
command=[args.compiler]+(['c++'] if Path(args.compiler).stem=='zig' else [])
subprocess.run(command+[str(p),'-std=c++17','-O1','-lws2_32','-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)
