from openalea.lpy import *
import traceback as tb
from string import ascii_letters

import pytest

def test_lstring2py():
    """Test conversion while the declared module classes are active."""
    context = LsysContext()
    context.makeCurrent()
    try:
        declare("tralala,toto")
        source = "FF[+F]tralala(2)[toto]"
        modules = eval(lstring2py(source))
        assert len(modules) == 10
        assert len(AxialTree(modules)) == 10
        assert len(AxialTree(source)) == 10
    finally:
        context.done()


lcode = """
# produce A
Axiom : F # B
production:
# produce C
# D --> D

F --> F # E

# comments
f :
    # produce I
    produce f
+ :
    produce - # J
"""    
    
def test_comments():
    """ Test comments in Lsystem parsing """
    l = Lsystem()
    opt = l.context().options.setSelection('Module declaration','Mandatory')
    assert opt == True and "Option have disappear or change name"
    l.set(lcode) # an exception should be raised if new module are declared
    l = Lsystem()
    l.set(lcode)
    assert len(l.context().declaredModules()) == 0 and "Some comment were interpreted as code and declare new modules." 
    
def test_parsingcorrespondance():
    """ Test parsing correspondance """
    l = Lsystem()
    pycode = l.set(lcode,debug=True)
    # It work only because rules are simple and do not necessitate new lines of code.
    assert lcode.count('\n') == pycode.count('\n') and "lines correspondance is maybe not preserved." 

def test_options_init():
    # Earlier tests can register single-letter modules in the shared table.
    table = ModuleClassTable.get()
    symbol = next(name for name in ascii_letters if table.find(name) is None)
    code = f"""
Axiom: {symbol}
###### INITIALISATION ######
def {LsysContext.InitialisationFunctionName}(context):
    context.options.setSelection("Module declaration", "Mandatory")
"""
    lsys = Lsystem()
    with pytest.raises(SyntaxError, match=f"Invalid symbol '{symbol}'"):
        lsys.setCode(code)

    lsys.setCode(f"module {symbol}\n{code}")
    assert lsys.axiom[0].name == symbol


def test_format_reading(verbose = False):
    version = 2.5
    s = LpyParsing.VersionTag % version 
    s+='\n'
    print(s)
    read_version = LpyParsing.getFormatVersion(s)
    print(read_version)
    assert read_version == version
    supported_versions = LpyParsing.formats
    for v in supported_versions:
        assert LpyParsing.isSupportedFormat(v)
    assert not LpyParsing.isSupportedFormat(max(supported_versions)+1)
    l = Lsystem()
    try :
        l.set(s)
        raised = False
    except:
        if verbose:
            tb.print_exc()
        raised = True
    if not raised:
        raise Exception('Unsupported lpy format do not raise exception!')

lmlcode = """
Axiom: A(0)
derivation length: 2
production:
A(x) :
    nproduce ( 
            B(1,x)
            C(2)
            )
    x /0
"""
def test_multi_line_production(verbose = False):
    """ multi line production """
    l = Lsystem()
    l.set(lmlcode)
    try:
        l.iterate()
    except Exception as e:
        import sys         
        lineno = tb.extract_tb(sys.exc_info()[2])[-1][1]
        assert lineno == 10
        


def test_python_builds_rules_and_host_code_in_tree_order(tmp_path):
    fragment = tmp_path / "fragment.lpy"
    fragment.write_text('events.append("paste")\n')
    source = f'''\
events = ["before"]
%pastefile {fragment}
note = """
production:
module DocstringOnly
endlsystem
"""
module OrderedTreeNode(weight), OrderedTreeResult(value), OrderedTreeDrawing(value), Tail
events.append(OrderedTreeNode.name)
def open_branch():
    nproduce [
Axiom:
    nproduce OrderedTreeNode(seed)
    produce Tail
derivation length: 1
production:
group 1:
OrderedTreeNode(x):
    produce OrderedTreeNode(x + 100)
endgroup
OrderedTreeNode(x):
    produce OrderedTreeNode(x + 1)
decomposition:
maximum depth: 1
OrderedTreeNode(x):
    produce OrderedTreeResult(x)
interpretation:
maximum depth: 1
OrderedTreeResult(x):
    produce OrderedTreeDrawing(x)
endlsystem
events.append("after")
###### INITIALISATION ######
def __initialiseContext__(context):
    context["seed"] = 4
'''
    system = Lsystem()
    generated = system.setCode(source, debug=True)
    main_source = source.split("###### INITIALISATION ######", 1)[0]
    assert generated.count("\n") == main_source.count("\n")
    assert system.context()["events"] == ["before", "paste", "OrderedTreeNode", "after"]
    assert system.nbProductionRules(1) == 1
    assert system.nbProductionRules() == system.nbDecompositionRules() == system.nbInterpretationRules() == 1
    result = system.derive()
    drawing = system.interpret(result)
    assert [(module.name, module.args) for module in drawing] == [("OrderedTreeDrawing", [5]), ("Tail", [])]


if __name__ == '__main__':    
    test_func = [ (n,v) for n,v in list(globals().items()) if 'test' in n]
    test_func.sort(lambda x,y : cmp(x[1].__code__.co_firstlineno,y[1].__code__.co_firstlineno))
    for tfn,tf in test_func:
        print(tfn)
        try:
            tf()
        except:
            tb.print_exc()
