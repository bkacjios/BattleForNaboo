// Marks pointers that live in game memory: inserts " P32 " after their star (or after a typedef name). Prints FILE\tOFFSET.
// Rule: a pointer is stored (32-bit) when it is a struct field, an array element, what another pointer points to, a file
// scope or static variable, a sizeof operand, or a local whose address is taken. Locals, parameters, results stay 64-bit.
#include <clang/AST/ASTConsumer.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/AST/TypeLoc.h>
#include <clang/Frontend/CompilerInstance.h>
#include <clang/Frontend/FrontendAction.h>
#include <clang/Lex/Lexer.h>
#include <clang/Tooling/CommonOptionsParser.h>
#include <clang/Tooling/Tooling.h>
#include <llvm/Support/CommandLine.h>
#include <set>
using namespace clang; using namespace clang::tooling;
struct V : RecursiveASTVisitor<V> {
  ASTContext &C; SourceManager &M; std::set<const VarDecl*> taken; int pass=0; V(ASTContext &c):C(c),M(c.getSourceManager()){}
  bool ours(SourceLocation l){ auto f=M.getFilename(M.getSpellingLoc(l)); return (f.contains("/src/")); }
  void mark(SourceLocation l,bool after){ if(l.isInvalid())return; l=M.getSpellingLoc(l); if(!ours(l)||M.isWrittenInScratchSpace(l))return; unsigned o=M.getFileOffset(l); if(after) o+=Lexer::MeasureTokenLength(l,M,C.getLangOpts()); llvm::outs()<<M.getFilename(l)<<'\t'<<o<<'\n'; }
  void walk(TypeLoc t,bool stored){ 
    for(;;){ if(t.isNull())return; if(auto q=t.getAs<QualifiedTypeLoc>()){t=q.getUnqualifiedLoc();continue;}
      if(auto p=t.getAs<ParenTypeLoc>()){t=p.getInnerLoc();continue;} if(auto p=t.getAs<AttributedTypeLoc>()){t=p.getModifiedLoc();continue;} if(auto m=t.getAs<MacroQualifiedTypeLoc>()){t=m.getInnerLoc();continue;} break; }
    if(auto p=t.getAs<PointerTypeLoc>()){ if(stored) mark(p.getStarLoc(),true); walk(p.getPointeeLoc(),true); return; }
    if(auto a=t.getAs<ArrayTypeLoc>()){ walk(a.getElementLoc(),true); return; }
    if(auto f=t.getAs<FunctionTypeLoc>()){ walk(f.getReturnLoc(),false); return; }   // parameters are visited as declarations
    if(auto d=t.getAs<TypedefTypeLoc>()) if(stored&&t.getType()->isPointerType()) mark(d.getNameLoc(),true);
  }
  bool VisitUnaryOperator(UnaryOperator*u){ if(!pass&&u->getOpcode()==UO_AddrOf) if(auto*d=dyn_cast<DeclRefExpr>(u->getSubExpr()->IgnoreParens())) if(auto*v=dyn_cast<VarDecl>(d->getDecl())) taken.insert(v); return true; }
  bool VisitDeclaratorDecl(DeclaratorDecl*d){ if(!pass||!d->getTypeSourceInfo())return true; bool s=isa<FieldDecl>(d); if(auto*v=dyn_cast<VarDecl>(d)) s=!isa<ParmVarDecl>(v)&&v->hasGlobalStorage()||taken.count(v); walk(d->getTypeSourceInfo()->getTypeLoc(),s); return true; }
  bool VisitTypedefNameDecl(TypedefNameDecl*d){ if(pass) walk(d->getTypeSourceInfo()->getTypeLoc(),false); return true; }
  bool VisitExplicitCastExpr(ExplicitCastExpr*c){ if(pass) walk(c->getTypeInfoAsWritten()->getTypeLoc(),false); return true; }
  bool VisitCompoundLiteralExpr(CompoundLiteralExpr*c){ if(pass) walk(c->getTypeSourceInfo()->getTypeLoc(),false); return true; }
  bool VisitUnaryExprOrTypeTraitExpr(UnaryExprOrTypeTraitExpr*u){ if(pass&&u->isArgumentType()) walk(u->getArgumentTypeInfo()->getTypeLoc(),true); return true; }
};
struct A : ASTFrontendAction { std::unique_ptr<ASTConsumer> CreateASTConsumer(CompilerInstance&,StringRef)override{ struct X:ASTConsumer{ void HandleTranslationUnit(ASTContext&c)override{ V v(c); v.TraverseDecl(c.getTranslationUnitDecl()); v.pass=1; v.TraverseDecl(c.getTranslationUnitDecl()); } }; return std::make_unique<X>(); } };
static llvm::cl::OptionCategory K("mark");
int main(int n,const char**v){ auto o=CommonOptionsParser::create(n,v,K); if(!o){llvm::errs()<<toString(o.takeError());return 1;} ClangTool t(o->getCompilations(),o->getSourcePathList()); t.appendArgumentsAdjuster(getInsertArgumentAdjuster({"-w","-resource-dir=/usr/lib/clang/23"},ArgumentInsertPosition::END)); return t.run(newFrontendActionFactory<A>().get()); }
