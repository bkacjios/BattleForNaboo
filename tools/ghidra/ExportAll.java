// Dumps decompilation, function index, strings and call graph for grep-based analysis.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.data.StringDataInstance;
import java.io.*;
import java.util.*;

public class ExportAll extends GhidraScript {
    @Override
    public void run() throws Exception {
        String outDir = getScriptArgs()[0];
        new File(outDir + "/decomp").mkdirs();
        DecompInterface di = new DecompInterface();
        di.openProgram(currentProgram);
        FunctionManager fm = currentProgram.getFunctionManager();
        try (PrintWriter idx = new PrintWriter(outDir + "/functions.tsv");
             PrintWriter calls = new PrintWriter(outDir + "/callgraph.tsv")) {
            idx.println("entry\tname\tsize\tcallers\tcallees");
            for (Function f : fm.getFunctions(true)) {
                if (monitor.isCancelled()) break;
                Set<Function> callers = f.getCallingFunctions(monitor);
                Set<Function> callees = f.getCalledFunctions(monitor);
                idx.printf("%s\t%s\t%d\t%d\t%d%n", f.getEntryPoint(), f.getName(),
                    f.getBody().getNumAddresses(), callers.size(), callees.size());
                for (Function c : callees) calls.printf("%s\t%s%n", f.getEntryPoint(), c.getEntryPoint());
                if (f.isThunk() || f.isExternal()) continue;
                DecompileResults r = di.decompileFunction(f, 60, monitor);
                String bucket = f.getEntryPoint().toString().substring(0, 5);
                File d = new File(outDir + "/decomp/" + bucket); d.mkdirs();
                try (PrintWriter w = new PrintWriter(new File(d, f.getEntryPoint() + ".c"))) {
                    w.println("// " + f.getName() + " @ " + f.getEntryPoint());
                    w.println(r.decompileCompleted() ? r.getDecompiledFunction().getC() : "// FAILED: " + r.getErrorMessage());
                }
            }
        }
        try (PrintWriter s = new PrintWriter(outDir + "/strings.tsv")) {
            s.println("addr\tstring\treferenced_from");
            for (Data d : currentProgram.getListing().getDefinedData(true)) {
                if (!d.hasStringValue()) continue;
                StringBuilder refs = new StringBuilder();
                for (Reference ref : getReferencesTo(d.getAddress())) {
                    Function f = getFunctionContaining(ref.getFromAddress());
                    refs.append(f != null ? f.getEntryPoint().toString() : ref.getFromAddress().toString()).append(' ');
                }
                String v = StringDataInstance.getStringDataInstance(d).getStringValue();
                if (v == null) continue;
                s.printf("%s\t%s\t%s%n", d.getAddress(), v.replace("\t","\\t").replace("\n","\\n").replace("\r","\\r"), refs.toString().trim());
            }
        }
        di.dispose();
    }
}
