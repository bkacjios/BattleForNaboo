// Compiler plugin of the 64-bit builds (RE_64): clang -fpass-plugin=ptr32.so.
//
// The game keeps 32-bit addresses in its memory: in fields marked P32 (__ptr32), and in plain 32-bit numbers. Everything the
// game points to lies in one window of 4 GB, 0x1_0000_0000 to 0x1_FFFF_FFFF, so such an address is the low half of the real
// one. This adds the high half where a program uses it:
//
//   - loads, stores, calls, copies and conversions of __ptr32 pointers
//   - integers converted to pointers, when they have no high half (0 stays NULL)
//   - pointer parameters, and pointers from functions of the game: other files may declare them as u32
//   - u32 indices: 0xFFFFFFFF is -1, as it is with 32-bit addresses
//   - initial values of static __ptr32 variables, stored before main: there is no relocation for half an address
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/InstIterator.h>
#include <llvm/IR/IntrinsicInst.h>
#include <llvm/IR/Operator.h>
#include <llvm/Passes/PassBuilder.h>
#include <llvm/Plugins/PassPlugin.h>
#include <llvm/Transforms/Utils/ModuleUtils.h>
using namespace llvm;

namespace {

constexpr uint64_t kWindow = 1ull << 32;

// clang's address spaces of __ptr32 __sptr and __ptr32 __uptr
bool isShort(Type* t)
{
    return t->isPointerTy() && (t->getPointerAddressSpace() == 270 || t->getPointerAddressSpace() == 271);
}

bool isPlain(Type* t) { return t->isPointerTy() && t->getPointerAddressSpace() == 0; }

// The full pointer of a __ptr32 one. mayBeNull: 0 stays NULL; not needed where it is followed.
Value* widen(IRBuilder<>& b, Value* v, bool mayBeNull)
{
    Value* low = b.CreatePtrToInt(v, b.getInt32Ty());
    Value* full = b.CreateOr(b.CreateZExt(low, b.getInt64Ty()), b.getInt64(kWindow));
    if (mayBeNull)
        full = b.CreateSelect(b.CreateICmpEQ(low, b.getInt32(0)), b.getInt64(0), full);
    return b.CreateIntToPtr(full, b.getPtrTy());
}

// A 64-bit number that may be only the low half of an address, zero- or sign-extended.
Value* complete(IRBuilder<>& b, Value* v)
{
    Value* high = b.CreateAShr(v, 32);
    Value* noHigh = b.CreateICmpULT(b.CreateAdd(high, b.getInt64(1)), b.getInt64(2));   // 0 or -1
    Value* full = b.CreateOr(b.CreateAnd(v, b.getInt64(0xFFFFFFFF)), b.getInt64(kWindow));
    return b.CreateSelect(b.CreateAnd(noHigh, b.CreateICmpNE(v, b.getInt64(0))), full, v);
}

Value* completePointer(IRBuilder<>& b, Value* p)
{
    return b.CreateIntToPtr(complete(b, b.CreatePtrToInt(p, b.getInt64Ty())), b.getPtrTy());
}

// Constants such as (HANDLE)-1, so that they equal the same value read back from a __ptr32. nullptr: nothing to change.
Constant* completeConstant(Constant* c)
{
    if (auto* e = dyn_cast<ConstantExpr>(c)) {
        if (e->getOpcode() == Instruction::IntToPtr && isPlain(e->getType()))
            if (auto* n = dyn_cast<ConstantInt>(e->getOperand(0))) {
                const int64_t v = n->getSExtValue();
                if (v && (v >> 32 == 0 || v >> 32 == -1))
                    return ConstantExpr::getIntToPtr(
                        ConstantInt::get(Type::getInt64Ty(c->getContext()), (uint32_t)v | kWindow), c->getType());
            }
    }
    return nullptr;
}

struct Pointers : PassInfoMixin<Pointers> {
    static bool isRequired() { return true; }

    static bool isGameFunction(CallBase* c)
    {
        if (isa<IntrinsicInst>(c) || c->isInlineAsm())
            return false;
        Function* f = c->getCalledFunction();
        return !f || f->getName().contains("re_fn_");
    }

    // Constant expressions that contain a conversion from __ptr32 or from an integer become instructions first.
    static bool needsExpansion(Constant* c)
    {
        auto* e = dyn_cast<ConstantExpr>(c);
        if (!e)
            return false;
        if (isShort(e->getType()))
            return true;
        for (auto& o : e->operands())
            if (isShort(o->getType()) || needsExpansion(cast<Constant>(o)))
                return true;
        return e->getOpcode() == Instruction::IntToPtr && !isa<ConstantInt>(e->getOperand(0));
    }

    static void expand(Function& f)
    {
        SmallVector<Instruction*> work;
        for (auto& i : instructions(f))
            work.push_back(&i);
        while (!work.empty()) {
            Instruction* i = work.pop_back_val();
            if (isa<SwitchInst>(i) || i->isEHPad())
                continue;
            for (unsigned n = 0; n < i->getNumOperands(); n++) {
                auto* c = dyn_cast<Constant>(i->getOperand(n));
                if (!c)
                    continue;
                if (Constant* k = completeConstant(c)) {
                    i->setOperand(n, k);
                } else if (needsExpansion(c)) {
                    Instruction* e = cast<ConstantExpr>(c)->getAsInstruction();
                    auto* phi = dyn_cast<PHINode>(i);
                    e->insertBefore(phi ? phi->getIncomingBlock(n)->getTerminator()->getIterator() : i->getIterator());
                    if (phi)   // the same block can come in twice, with one value
                        for (unsigned k = n; k < phi->getNumIncomingValues(); k++)
                            if (phi->getIncomingBlock(k) == phi->getIncomingBlock(n))
                                phi->setIncomingValue(k, e);
                    if (!phi)
                        i->setOperand(n, e);
                    work.push_back(e);
                }
            }
        }
    }

    static void copy(IRBuilder<>& b, MemIntrinsic* m)
    {
        auto* t = dyn_cast<MemTransferInst>(m);
        const bool dst = isShort(m->getRawDest()->getType()), src = t && isShort(t->getRawSource()->getType());
        if (!dst && !src)
            return;
        Value* d = dst ? widen(b, m->getRawDest(), false) : m->getRawDest();
        if (t) {
            Value* s = src ? widen(b, t->getRawSource(), false) : t->getRawSource();
            if (isa<MemMoveInst>(t))
                b.CreateMemMove(d, m->getDestAlign(), s, t->getSourceAlign(), m->getLength(), m->isVolatile());
            else
                b.CreateMemCpy(d, m->getDestAlign(), s, t->getSourceAlign(), m->getLength(), m->isVolatile());
        } else {
            b.CreateMemSet(d, cast<MemSetInst>(m)->getValue(), m->getLength(), m->getDestAlign(), m->isVolatile());
        }
        m->eraseFromParent();
    }

    PreservedAnalyses run(Function& f, FunctionAnalysisManager&)
    {
        if (f.isDeclaration())
            return PreservedAnalyses::all();
        expand(f);
        SmallVector<Instruction*> all;
        for (auto& i : instructions(f))
            all.push_back(&i);

        IRBuilder<> top(&*f.getEntryBlock().getFirstInsertionPt());
        if (!f.hasLocalLinkage() || f.hasAddressTaken())
            for (auto& a : f.args())
                if (isPlain(a.getType()) && !a.hasByValAttr() && !a.hasStructRetAttr() && !a.use_empty()) {
                    Value* in = top.CreatePtrToInt(&a, top.getInt64Ty());
                    Value* p = top.CreateIntToPtr(complete(top, in), top.getPtrTy());
                    a.replaceUsesWithIf(p, [&](Use& u) { return u.getUser() != in; });
                }

        for (Instruction* i : all) {
            if (isa<PHINode>(i))
                continue;
            IRBuilder<> b(i);
            if (auto* c = dyn_cast<AddrSpaceCastInst>(i)) {
                if (isShort(c->getSrcTy()) && !isShort(c->getDestTy())) {
                    i->replaceAllUsesWith(widen(b, i->getOperand(0), true));
                    i->eraseFromParent();
                } else if (isPlain(c->getSrcTy()) && isShort(c->getDestTy())) {
                    // LLVM 23 crashes on this conversion once it has made vectors of it
                    Value* low = b.CreateTrunc(b.CreatePtrToInt(i->getOperand(0), b.getInt64Ty()), b.getInt32Ty());
                    i->replaceAllUsesWith(b.CreateIntToPtr(low, c->getDestTy()));
                    i->eraseFromParent();
                }
                continue;
            }
            if (auto* c = dyn_cast<IntToPtrInst>(i)) {
                if (isPlain(c->getDestTy())) {
                    Value* n = b.CreateZExtOrTrunc(i->getOperand(0), b.getInt64Ty());
                    i->setOperand(0, complete(b, n));
                }
                continue;
            }
            if (auto* c = dyn_cast<PtrToIntInst>(i)) {
                if (isShort(c->getSrcTy()) && c->getType()->getIntegerBitWidth() > 32) {
                    i->replaceAllUsesWith(b.CreatePtrToInt(widen(b, i->getOperand(0), true), i->getType()));
                    i->eraseFromParent();
                }
                continue;
            }
            if (auto* m = dyn_cast<MemIntrinsic>(i)) {
                copy(b, m);
                continue;
            }
            // A u32 index of 0xFFFFFFFF is -1 where addresses have 32 bits: extended with its sign it is here too.
            if (auto* g = dyn_cast<GetElementPtrInst>(i)) {
                for (auto& x : g->indices())
                    if (auto* z = dyn_cast<ZExtInst>(x); z && z->getSrcTy()->isIntegerTy(32))
                        x.set(b.CreateSExt(z->getOperand(0), z->getDestTy()));
                continue;
            }
            int followed = -1;   // the operand that is an address in use
            if (isa<LoadInst>(i) || isa<AtomicRMWInst>(i) || isa<AtomicCmpXchgInst>(i))
                followed = 0;
            else if (isa<StoreInst>(i))
                followed = 1;
            else if (auto* c = dyn_cast<CallBase>(i)) {
                followed = (int)c->getCalledOperandUse().getOperandNo();
                if (!isa<IntrinsicInst>(i))   // arguments of "..."
                    for (unsigned n = c->getFunctionType()->getNumParams(); n < c->arg_size(); n++)
                        if (isShort(c->getArgOperand(n)->getType()))
                            c->setArgOperand(n, widen(b, c->getArgOperand(n), true));
            }
            if (followed >= 0 && isShort(i->getOperand(followed)->getType()))
                i->setOperand(followed, widen(b, i->getOperand(followed), false));
            if (auto* c = dyn_cast<CallInst>(i))
                if (isPlain(c->getType()) && !c->isMustTailCall() && isGameFunction(c) && !c->use_empty()) {
                    IRBuilder<> after(c->getNextNode());
                    Value* in = after.CreatePtrToInt(c, after.getInt64Ty());
                    Value* p = after.CreateIntToPtr(complete(after, in), after.getPtrTy());
                    c->replaceUsesWithIf(p, [&](Use& u) { return u.getUser() != in; });
                }
        }
        return PreservedAnalyses::none();
    }
};

struct Initializers : PassInfoMixin<Initializers> {
    static bool isRequired() { return true; }
    using Path = SmallVector<unsigned>;
    using Found = SmallVector<std::pair<Path, Constant*>>;

    // The value without its addresses in __ptr32 fields, which go to `out`.
    static Constant* strip(Constant* c, Path& at, Found& out)
    {
        Type* t = c->getType();
        if (isShort(t)) {
            if (isa<ConstantPointerNull>(c) || isa<UndefValue>(c))
                return c;
            if (auto* e = dyn_cast<ConstantExpr>(c))
                if (e->getOpcode() == Instruction::IntToPtr && isa<ConstantInt>(e->getOperand(0)))
                    return c;
            out.push_back({at, c});
            return Constant::getNullValue(t);
        }
        if (Constant* k = completeConstant(c))
            return k;
        auto* g = dyn_cast<ConstantAggregate>(c);
        if (!g)
            return c;
        SmallVector<Constant*> v;
        for (unsigned i = 0; i < g->getNumOperands(); i++) {
            at.push_back(i);
            v.push_back(strip(g->getOperand(i), at, out));
            at.pop_back();
        }
        if (auto* s = dyn_cast<StructType>(t))
            return ConstantStruct::get(s, v);
        if (auto* a = dyn_cast<ArrayType>(t))
            return ConstantArray::get(a, v);
        return c;
    }

    PreservedAnalyses run(Module& m, ModuleAnalysisManager&)
    {
        Function* f = nullptr;
        IRBuilder<> b(m.getContext());
        SmallVector<GlobalVariable*> all;
        for (auto& g : m.globals())
            if (g.hasInitializer() && !g.getName().starts_with("llvm."))
                all.push_back(&g);
        for (auto* g : all) {
            Path at;
            Found found;
            Constant* rest = strip(g->getInitializer(), at, found);
            if (rest != g->getInitializer())
                g->setInitializer(rest);
            if (found.empty())
                continue;
            g->setConstant(false);
            if (g->hasSection() && g->getSection().contains("rodata"))
                g->setSection("");
            if (!f) {
                f = Function::Create(FunctionType::get(b.getVoidTy(), false), GlobalValue::InternalLinkage, "re_ptr32_init", m);
                b.SetInsertPoint(BasicBlock::Create(m.getContext(), "", f));
            }
            for (auto& [path, c] : found) {
                SmallVector<Value*> index{b.getInt32(0)};
                for (unsigned k : path)
                    index.push_back(b.getInt32(k));
                b.CreateAlignedStore(b.CreatePtrToInt(c, b.getInt32Ty()),
                    b.CreateInBoundsGEP(g->getValueType(), g, index), Align(1));
            }
        }
        if (!f)
            return PreservedAnalyses::all();
        b.CreateRetVoid();
        appendToGlobalCtors(m, f, 101);
        return PreservedAnalyses::none();
    }
};

}   // namespace

extern "C" PassPluginLibraryInfo llvmGetPassPluginInfo()
{
    return {LLVM_PLUGIN_API_VERSION, "ptr32", "1", [](PassBuilder& b) {
        b.registerPipelineStartEPCallback([](ModulePassManager& m, OptimizationLevel) {
            m.addPass(Initializers());
            m.addPass(createModuleToFunctionPassAdaptor(Pointers()));
        });
    }};
}
