import unreal
for cn in ['BlueprintGraphEditor','BlueprintGraphPinLibrary','BlueprintGraphPin']:
    c = getattr(unreal, cn)
    unreal.log("PROBE2 %s: %s" % (cn, ",".join(m for m in dir(c) if not m.startswith('_') and m not in dir(unreal.Object))))
for m in ['add_function_graph','call_method','find_event_graph','list_events','add_event_override']:
    unreal.log("PROBE2DOC %s: %s" % (m, (getattr(unreal.BlueprintEditorLibrary, m).__doc__ or '')[:600].replace('\n',' | ')))
