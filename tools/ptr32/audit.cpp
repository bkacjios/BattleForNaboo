// Finds arithmetic that is right with 32-bit addresses only: audit -p BUILD_DIR FILES. Prints FILE:LINE: KIND: the expression.
//   compare   a 32-bit number, which may be half an address, with a 64-bit one
//   minus     the difference of the two
//   index     a pointer moved by a u32 that comes from a subtraction: a negative one wraps around in 32 bits only
#include <clang/AST/ASTConsumer.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Frontend/CompilerInstance.h>
#include <clang/Frontend/FrontendAction.h>
#include <clang/Lex/Lexer.h>
#include <clang/Tooling/CommonOptionsParser.h>
#include <clang/Tooling/Tooling.h>
#include <llvm/Support/CommandLine.h>
using namespace clang;
using namespace clang::tooling;

struct V : RecursiveASTVisitor<V> {
    ASTContext& C;
    V(ASTContext& c) : C(c) {}
    bool constant(const Expr* e) { Expr::EvalResult r; return e->EvaluateAsInt(r, C); }
    bool is64(const Expr* e) { return e->getType()->isIntegerType() && C.getTypeSize(e->getType()) == 64; }
    // a number of 32 bits that was made longer
    bool widened(const Expr* e)
    {
        auto* c = dyn_cast<ImplicitCastExpr>(e->IgnoreParens());
        if (!c || c->getCastKind() != CK_IntegralCast || !is64(c))
            return false;
        auto* s = c->getSubExpr();
        return C.getTypeSize(s->getType()) == 32 && !constant(s);
    }
    bool subtracts(const Expr* e)
    {
        e = e->IgnoreParenImpCasts();
        if (auto* b = dyn_cast<BinaryOperator>(e))
            return b->getOpcode() == BO_Sub || subtracts(b->getLHS()) || subtracts(b->getRHS());
        if (auto* u = dyn_cast<UnaryOperator>(e))
            return u->getOpcode() == UO_Minus || u->getOpcode() == UO_Not;
        return false;
    }
    void report(const Expr* e, const char* kind)
    {
        auto& m = C.getSourceManager();
        auto l = m.getExpansionLoc(e->getBeginLoc());
        auto t = Lexer::getSourceText(m.getExpansionRange(e->getSourceRange()), m, C.getLangOpts()).str();
        std::replace(t.begin(), t.end(), '\n', ' ');
        llvm::outs() << m.getFilename(l) << ':' << m.getExpansionLineNumber(l) << ": " << kind << ": " << t.substr(0, 150) << '\n';
    }
    void index(const Expr* whole, const Expr* i)
    {
        const Expr* s = i->IgnoreParenImpCasts();
        if (s->getType()->isUnsignedIntegerType() && C.getTypeSize(s->getType()) == 32 && !constant(s) && subtracts(s))
            report(whole, "index");
    }
    bool VisitBinaryOperator(BinaryOperator* b)
    {
        auto *l = b->getLHS(), *r = b->getRHS();
        if (b->isComparisonOp() || b->getOpcode() == BO_Sub) {
            if (is64(l) && is64(r) && ((widened(l) && !widened(r) && !constant(r)) || (widened(r) && !widened(l) && !constant(l))))
                report(b, b->isComparisonOp() ? "compare" : "minus");
        }
        if (b->isAdditiveOp() || b->getOpcode() == BO_AddAssign || b->getOpcode() == BO_SubAssign) {
            if (l->getType()->isPointerType() && r->getType()->isIntegerType())
                index(b, r);
            if (r->getType()->isPointerType() && l->getType()->isIntegerType())
                index(b, l);
        }
        return true;
    }
    bool VisitArraySubscriptExpr(ArraySubscriptExpr* a) { index(a, a->getIdx()); return true; }
};
struct A : ASTFrontendAction {
    std::unique_ptr<ASTConsumer> CreateASTConsumer(CompilerInstance&, StringRef) override
    {
        struct X : ASTConsumer { void HandleTranslationUnit(ASTContext& c) override { V(c).TraverseDecl(c.getTranslationUnitDecl()); } };
        return std::make_unique<X>();
    }
};
static llvm::cl::OptionCategory K("audit");
int main(int n, const char** v)
{
    auto o = CommonOptionsParser::create(n, v, K);
    if (!o) { llvm::errs() << toString(o.takeError()); return 1; }
    ClangTool t(o->getCompilations(), o->getSourcePathList());
    t.appendArgumentsAdjuster(getInsertArgumentAdjuster({"-w", "-resource-dir=/usr/lib/clang/23"}, ArgumentInsertPosition::END));
    return t.run(newFrontendActionFactory<A>().get());
}
