package sgdk.xgm2tool.format;
import java.nio.file.*;
import java.lang.reflect.Method;
public class LoopFix {
    // usage: LoopFix in.xgm out.xgc fmLoopAddr psgLoopAddr  (byte offsets in the raw streams, -1 = no loop): runs the tool's own FM/PSG optimizer and packer
    public static void main(String[] a) throws Exception {
        byte[] d = Files.readAllBytes(Paths.get(a[0]));
        XGM xgm = new XGM(d);
        int fa = Integer.parseInt(a[2]), pa = Integer.parseInt(a[3]);
        if (fa >= 0) { for (int i = 0; i < xgm.FMcommands.size(); i++) if (xgm.FMcommands.get(i).getOriginOffset() == fa) { xgm.FMcommands.add(i, new XGMFMCommand.LoopStartCommand()); break; } }
        if (pa >= 0) { for (int i = 0; i < xgm.PSGcommands.size(); i++) if (xgm.PSGcommands.get(i).getOriginOffset() == pa) { xgm.PSGcommands.add(i, new XGMPSGCommand.LoopStartCommand()); break; } }
        xgm.updateTimes();
        for (String n : new String[] {"optimizeCommands"}) { Method m = XGM.class.getDeclaredMethod(n); m.setAccessible(true); m.invoke(xgm); }
        xgm.updateTimes(); xgm.updateOffsets();
        Method m = XGM.class.getDeclaredMethod("updateLoopOffsets"); m.setAccessible(true); m.invoke(xgm);
        xgm.packed = true;
        Files.write(Paths.get(a[1]), xgm.asByteArray());
    }
}
