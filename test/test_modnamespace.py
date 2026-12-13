from openalea.lpy import *

from testresources import active_context


def test_modclasstable():
    """Verify that the shared table resolves its active classes and aliases."""
    table = ModuleClassTable.get()
    classes = table.getClasses()
    by_id = {module.id: module for module in classes}
    assert len(by_id) == len(classes)
    assert {module.id for module in ModuleClass.predefinedClasses} <= by_id.keys()

    by_name = {}
    for module in classes:
        assert table.find(module.id).name == module.name
        for name in [module.name, *module.aliases]:
            assert name not in by_name
            by_name[name] = module.id

    names = table.getNames()
    assert sorted(names) == sorted(by_name)
    for name in names:
        assert table.find(name).id == by_name[name]


lcode1 = """
module BABA

Axiom: BABA
"""

lcode2 = """
module BA

Axiom: BABA
"""

def test_modnamespace():
    """ Test creation of axiom with declared module name and lsyscontext namespace of module declaration """
    l1 = Lsystem()
    l1.set(lcode1)
    assert len(l1.axiom) == 1
    l2 = Lsystem()
    l2.set(lcode2)    
    assert len(l2.axiom) == 2


lcode3 = """
matched = False
def end():
    assert matched

module BABA,DADA


Axiom: BABA
production:
BABA :
    global matched
    matched = True
    produce DADA
"""

def test_querymodname():
    """ Test creation of lstring pattern with declared module name """
    l = Lsystem()
    l.set(lcode3)
    r = l.iterate()
    assert len(r) == 1

def test_nodeclaration():
    """ Test mandatory module declaration """
    l = Lsystem()
    l.context().options.setSelection('Module declaration','Mandatory')
    try:
        l.set('Axiom: H')
        failed = False
    except:
        failed = True
    assert failed and "Mandatory module declaration do not work"
    
def test_nodeclaration_withdeclaredmodule():
    """ Test mandatory module declaration with module declared in another namespace """
    lp = Lsystem()
    #lp.set('Axiom: H')
    lp.context().declare('H')
    l = Lsystem()
    l.context().options.setSelection('Module declaration','Mandatory')
    try:
        l.set('Axiom: H')
        failed = False
    except:
        failed = True
    assert failed and "Mandatory module declaration do not work"
    
def test_nodeclaration_withgloballydeclaredmodule():
    """ Test mandatory module declaration with module declared in python namespace """
    lc = LsysContext()
    lc.declare('H')
    with active_context(lc):
        l = Lsystem()
        l.context().options.setSelection('Module declaration', 'Mandatory')
        try:
            l.set('Axiom: H')
            failed = False
        except:
            failed = True
        assert failed and "Mandatory module declaration do not work"


def test_alias_declared():
    """ Test name of module originally declared as alias """
    a = AxialTree('GetUp')
    assert len(a) == 1
    a = AxialTree('repexp')
    assert len(a) == 1 and a == AxialTree('x')


def test_scale_declaration():
    """ Test if we had a scale property declaration to a class """
    first = LsysContext()
    second = LsysContext()
    default_scale = ModuleClass.DEFAULT_SCALE
    with active_context(first):
        a = AxialTree('T')
        assert a[0].mclass.scale == default_scale
        a[0].mclass.scale = 5
        assert a[0].mclass.scale == 5
        with active_context(second):
            b = AxialTree('T')
            assert b[0].mclass.scale == default_scale
        assert b[0].mclass.scale == 5


if __name__ == '__main__':
    import traceback as tb
    test_func = [ (n,v) for n,v in list(globals().items()) if 'test' in n]
    test_func.sort(lambda x,y : cmp(x[1].__code__.co_firstlineno,y[1].__code__.co_firstlineno))
    for tfn,tf in test_func:
        print(tfn)
        try:
            tf()
        except:
            tb.print_exc()
