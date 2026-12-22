// The EXE is linked incrementally: .text starts with a table of `jmp function`, one per function.
// Creates the functions the analysis missed (those only reached through pointers).
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;

public class CreateJumpTableFunctions extends GhidraScript {
    @Override
    public void run() throws Exception {
        Address start = currentProgram.getMemory().getBlock(".text").getStart();
        int n = 0, failed = 0;
        for (Address a = start.add(5); getByte(a) == (byte) 0xe9; a = a.add(5)) {
            Address t = a.add(5L + getInt(a.add(1)));
            if (getFunctionAt(t) != null) continue;
            if (getInstructionAt(t) == null) disassemble(t);
            if (createFunction(t, null) != null) n++;
            else { failed++; println("ANNOTATION ERROR no function at " + t); }
        }
        println("jump table: created " + n + " functions, " + failed + " failed");
    }
}
