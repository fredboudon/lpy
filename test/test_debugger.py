import pytest

from openalea.lpy import *

class MDebugger(LpyDebugger):
    def __init__(self):
        LpyDebugger.__init__(self)
    def begin(self,src,direction):
        self.direction = direction
        self.src = src
        print(('Axiom:',src))
    def end(self,result):
        print(('Result:',result))
    def total_match(self,pos_beg,pos_end,dest,prod_length,rule,args):
        print((pos_beg,pos_end,dest,prod_length,rule,args))
        assert self.src[pos_beg].name == 'B'
        if self.direction == eForward:
            print(('*', prod_length))
            print(dest)
            print((self.src[pos_beg:pos_end],'--',rule.lineno-1,'-->',dest[-prod_length:]))
        else:
            print((self.src[pos_beg:pos_end],'--',rule.lineno-1,'-->',dest[:prod_length]))
    def partial_match(self,pos_beg,pos_end,dest,rule,args):
        assert self.src[pos_beg].name == 'C'
        print((self.src[pos_beg:pos_end],'--',rule.lineno-1,'--> failed'))
    def identity(self,pos,dest):
        assert self.src[pos].name in 'AC'
        if self.direction == eForward:
            print((self.src[pos],'-- ID ->',dest[-1]))
        else:
            print((self.src[pos],'-- ID ->',dest[0]))

lcode = """
Axiom: BAABAC
production:
B --> D
C :  pass
endlsystem
"""
            
def test_debugger():
    l = Lsystem()
    l.set(lcode)
    d = MDebugger()
    l.setDebugger(d)
    l.iterate()
    
def test_debugger_backward():
    l = Lsystem()
    l.set("backward()\n"+lcode)
    d = MDebugger()
    l.setDebugger(d)
    l.iterate()

@pytest.mark.parametrize("direction", ["forward", "backward"])
@pytest.mark.parametrize("ignore_error", [False, True])
def test_derivation_debugger_can_propagate_or_skip_a_failed_body(direction, ignore_error):
    errors = []
    partial_matches = []

    class ErrorDebugger(LpyDebugger):
        def partial_match(self, begin, end, destination, rule, args):
            partial_matches.append((begin, end))

        def error_match(self, begin, end, destination, rule, args, trace):
            errors.append((begin, end, trace[1].args))
            return ignore_error

    system = Lsystem()
    system.set(f"{direction}()\nAxiom: A\nproduction:\nA: raise RuntimeError('failed body')\nA --> B\n")
    system.setDebugger(ErrorDebugger())
    if ignore_error:
        assert str(system.derive(1)) == "B"
    else:
        with pytest.raises(RuntimeError, match="failed body"):
            system.derive(1)
    assert errors == [(0, 1, ("failed body",))]
    assert partial_matches == ([(0, 1)] if ignore_error and direction == "backward" else [])


def test_sequence_breakpoint_can_be_set_before_derivation():
    matched = []

    class BreakpointDebugger(LpyDebugger):
        def total_match(self, begin, end, destination, length, rule, args):
            matched.append((begin, end))

    system = Lsystem()
    system.set("Axiom: AA\nproduction:\nA --> B\n")
    debugger = BreakpointDebugger()
    debugger.alwaysStop = False
    debugger.insertLstringBreakPointAt(1)
    assert debugger.hasLstringBreakPointAt(1)
    system.setDebugger(debugger)
    assert str(system.derive(1)) == "BB"
    assert matched == [(1, 2)]
    debugger.removeLstringBreakPointAt(1)
    assert not debugger.hasLstringBreakPointAt(1)


def test_detaching_debugger_in_begin_finishes_current_step():
    events = []
    system = Lsystem()
    system.set("Axiom: A\nproduction:\nA --> B\nB --> C\n")

    class DetachingDebugger(LpyDebugger):
        def begin(self, source, direction):
            events.append(str(source))
            assert system.getDebugger() is self
            system.clearDebugger()
            assert not system.hasDebugger() and system.getDebugger() is None

        def end(self, result):
            events.append(str(result))

    system.setDebugger(DetachingDebugger())
    assert system.hasDebugger()
    assert str(system.derive(2)) == "C"
    assert events == ["A", "B"]


if __name__ == '__main__':
    test_debugger()
    test_debugger_backward()