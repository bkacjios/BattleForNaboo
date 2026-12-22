// Applies decomp annotations to the program:
//   <root>/types/*.h                        C type definitions (parsed in file-name order)
//   <root>/annotations/functions/*.tsv   addr <TAB> name <TAB> C prototype (optional) <TAB> comment (optional)
//   <root>/annotations/globals/*.tsv     addr <TAB> name <TAB> C type (optional) <TAB> comment (optional)
// Lines starting with '#' are ignored. Errors are reported and skipped, never fatal.
import ghidra.app.script.GhidraScript;
import ghidra.app.cmd.function.ApplyFunctionSignatureCmd;
import ghidra.app.util.cparser.C.CParser;
import ghidra.app.util.parser.FunctionSignatureParser;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.SourceType;
import ghidra.util.data.DataTypeParser;
import java.io.File;
import java.nio.file.*;
import java.util.*;

public class ApplyAnnotations extends GhidraScript {
    int errors = 0;
    static final java.util.regex.Pattern CONV =
        java.util.regex.Pattern.compile("\\b(__cdecl|__stdcall|__fastcall|__thiscall)\\b");

    void err(String where, Exception e) {
        errors++;
        println("ANNOTATION ERROR " + where + ": " + e.getMessage());
    }

    @Override
    public void run() throws Exception {
        File root = new File(getScriptArgs()[0]);
        DataTypeManager dtm = currentProgram.getDataTypeManager();

        File[] headers = new File(root, "types").listFiles((d, n) -> n.endsWith(".h"));
        if (headers != null) {
            Arrays.sort(headers);
            // Parse each header on its own so one broken file only loses its own types.
            // Later headers see types from earlier ones (file-name order).
            int ok = 0;
            for (File h : headers) {
                try {
                    new CParser(dtm, true, null).parse(Files.readString(h.toPath()));
                    ok++;
                } catch (Exception e) { err("types/" + h.getName(), e); }
            }
            println("types: parsed " + ok + "/" + headers.length + " headers");
        }

        FunctionSignatureParser sigParser = new FunctionSignatureParser(dtm, null);
        DataTypeParser typeParser = new DataTypeParser(dtm, dtm, null, DataTypeParser.AllowedDataTypes.ALL);
        File dir = new File(root, "annotations");
        int nf = 0, ng = 0;
        {
            for (File file : tsv(new File(dir, "functions"))) for (String[] row : rows(file)) {
                String where = "functions/" + file.getName() + " " + row[0];
                try {
                    Address a = toAddr(row[0]);
                    Function f = getFunctionAt(a);
                    if (f == null) f = createFunction(a, null);
                    if (f == null) throw new Exception("no function at address");
                    f.setName(row[1], SourceType.USER_DEFINED);
                    if (row.length > 2 && !row[2].isBlank()) {
                        // This Ghidra's FunctionSignatureParser rejects calling-convention keywords
                        // and const: strip them, then apply the convention separately.
                        String proto = row[2];
                        java.util.regex.Matcher cm = CONV.matcher(proto);
                        String conv = cm.find() ? cm.group(1) : null;
                        proto = CONV.matcher(proto).replaceAll(" ").replaceAll("\\bconst\\b", " ")
                            .replaceAll("\\s+", " ").trim();
                        FunctionDefinitionDataType sig = sigParser.parse(f.getSignature(), proto);
                        if (conv != null)
                            sig.setCallingConvention(conv);
                        // A prototype without an explicit convention keeps the function's current one.
                        else if (sig.hasUnknownCallingConventionName() && !f.hasUnknownCallingConventionName())
                            sig.setCallingConvention(f.getCallingConventionName());
                        if (!new ApplyFunctionSignatureCmd(a, sig, SourceType.USER_DEFINED).applyTo(currentProgram))
                            throw new Exception("signature not applied: " + row[2]);
                    }
                    if (row.length > 3 && !row[3].isBlank()) f.setComment(row[3]);
                    nf++;
                } catch (Exception e) { err(where, e); }
            }
            for (File file : tsv(new File(dir, "globals"))) for (String[] row : rows(file)) {
                String where = "globals/" + file.getName() + " " + row[0];
                try {
                    Address a = toAddr(row[0]);
                    createLabel(a, row[1], true, SourceType.USER_DEFINED);
                    if (row.length > 2 && !row[2].isBlank()) {
                        DataType dt = typeParser.parse(row[2].replaceAll("\\bconst\\b", " ").trim());
                        DataUtilities.createData(currentProgram, a, dt, -1,
                            DataUtilities.ClearDataMode.CLEAR_ALL_CONFLICT_DATA);
                    }
                    if (row.length > 3 && !row[3].isBlank()) setPlateComment(a, row[3]);
                    ng++;
                } catch (Exception e) { err(where, e); }
            }
        }
        println("applied " + nf + " functions, " + ng + " globals, " + errors + " errors");
    }

    File[] tsv(File dir) {
        File[] f = dir.listFiles((d, n) -> n.endsWith(".tsv"));
        if (f == null) return new File[0];
        Arrays.sort(f);
        return f;
    }

    List<String[]> rows(File f) throws Exception {
        List<String[]> out = new ArrayList<>();
        if (!f.exists()) return out;
        for (String line : Files.readAllLines(f.toPath())) {
            if (line.isBlank() || line.startsWith("#")) continue;
            out.add(line.split("\t", -1));
        }
        return out;
    }
}
