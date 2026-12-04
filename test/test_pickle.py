from openalea.lpy import *
import pickle

from testresources import get_filename

MODEL = get_filename("../share/tutorial/04 - simple-plant-archi/02 - random-tree.lpy")

def te_st_pickle_lsystem():
    l = Lsystem(MODEL)
    buffer = pickle.dumps(l)
    print(buffer)
    nl = pickle.loads(buffer)
    assert l.axiom == nl.axiom

def test_pickle_lstring_as_str():
    l = Lsystem(MODEL)
    ls = l.derive(10)
    buffer = pickle.dumps(str(ls))
    print(buffer)
    nls = pickle.loads(buffer)
    assert str(ls) == nls

def test_pickle_lstring():
    l = Lsystem(MODEL)
    ls = l.derive(10)
    buffer = pickle.dumps(ls)
    print(buffer)
    nls = pickle.loads(buffer)
    assert ls == nls


def test_pickle_preserves_module_names_and_python_arguments():
    context = LsysContext()
    context.makeCurrent()
    try:
        context.declare("PicklePayload")
        payload = {"text": "quotes, [brackets] and \n", "values": [1, None]}
        module = ParamModule("PicklePayload")
        module.append(("pair", 2))
        module.append(payload)
        tree = AxialTree([AxialTree("["), module, module, AxialTree("]")])

        restored = pickle.loads(pickle.dumps(tree))
        assert pickle.loads(pickle.dumps(AxialTree())) == AxialTree()
        assert [item.name for item in restored] == ["[", "PicklePayload", "PicklePayload", "]"]
        assert restored[1].mclass.id == module.mclass.id
        assert restored[1].args == [("pair", 2), payload]
        assert restored[1].args[1] is restored[2].args[1]
    finally:
        context.done()

if __name__ == '__main__':
    test_pickle_lstring()
