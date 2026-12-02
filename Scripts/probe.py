import unreal
names = [n for n in dir(unreal) if ('K2Node' in n) or ('BlueprintEditorLibrary' in n) or ('BlueprintGraph' in n) or ('EdGraph' in n)]
unreal.log("PROBE_NAMES " + ",".join(sorted(names)))
be = getattr(unreal, 'BlueprintEditorLibrary', None)
if be: unreal.log("PROBE_BEL " + ",".join(m for m in dir(be) if not m.startswith('_')))
