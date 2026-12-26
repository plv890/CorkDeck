"""A crash reporter a game starts is answered as already over, and never becomes
the program that follows the game (runtime.c, wine_nx_note_child_program)."""
from pathlib import Path
import subprocess, tempfile
root=Path(__file__).resolve().parents[2]
source=(root/'horizon-wine/source/runtime.c').read_text()
start=source.index('#define CHAIN_DEPTH_MAX')
code=source[start:source.index("/* The program whose settings apply",start)]
fixture=r'''
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
typedef unsigned short WCHAR;
static int presents;
static int startup_successful_presents(void){return presents;}
#define log_line(...) ((void)0)
'''+code+r'''
static int note(const char *name){return wine_nx_note_child_program(name,u"\"x.exe\" --a",11);}
int main(void){
    strcpy(chain_target,"sdmc:/games/mina.exe");
    for(presents=0;presents<2;presents++){
        assert(note("sdmc:/games/crashpad_handler.exe")==1 && !chain_child[0]);
        assert(note("sdmc:/games/bin/Crashpad_Handler_64.EXE")==1 && !chain_child[0]);
    }
    presents=0;
    assert(note("sdmc:/games/real.exe")==1 && !strcmp(chain_child,"sdmc:/games/real.exe") && !strcmp(chain_child_args,"--a"));
    assert(note("sdmc:/games/crashpad_handler.exe")==1 && !strcmp(chain_child,"sdmc:/games/real.exe"));
    assert(note("sdmc:/games/my_crashpad_handler.exe")==1 && strstr(chain_child,"my_crashpad"));
    presents=1;
    assert(!note("sdmc:/games/real.exe"));
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'chain'
    subprocess.run(['cc','-D_GNU_SOURCE','-fsanitize=address,undefined','-pthread','-x','c','-','-o',exe],input=fixture,text=True,check=True)
    subprocess.run([exe],check=True,timeout=20)
print('crash reporters are skipped, launchers are still followed')
