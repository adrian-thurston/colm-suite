/*
 * Copyright 2001-2018 Adrian Thurston <thurston@colm.net>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

#ifndef _COLM_PARSEDATA_H
#define _COLM_PARSEDATA_H

#include <limits.h>

#include <iostream>

#include <avlmap.h>
#include <avlset.h>
#include <bstmap.h>
#include <vector.h>
#include <bstset.h>
#include <dlist.h>
#include <dlistmel.h>
#include <compare.h>

#include "libfsm/fsmgraph.h"
#include "libfsm/action.h"

#include "global.h"
#include "parsetree.h"
#include "cstring.h"
#include "pdagraph.h"
#include "pdarun.h"
#include "bytecode.h"
#include "program.h"
#include "internal.h"

using std::ostream;

extern exit_object endp;
void operator<<( std::ostream &out, exit_object & );
extern const char *objectName;
extern bool hostAdapters;

/* Forwards. */
struct LexReducer;
struct LangEl;
struct Compiler;
struct PdaCodeGen;
struct FsmCodeGen;

#define SHIFT_CODE 0x1
#define REDUCE_CODE 0x2
#define SHIFT_REDUCE_CODE 0x3

typedef Vector<const char**> CharVectVect;

/* This is used for tracking the current stack of include file/machine pairs. It is
 * is used to detect and recursive include structure. */
struct IncludeStackItem
{
	IncludeStackItem( const char *fileName )
		: fileName(fileName) {}

	const char *fileName;
};

typedef Vector<IncludeStackItem> IncludeStack;
typedef Vector<const char *> ArgsVector;

struct DefineArg
{
	DefineArg( String name, String value )
		: name(name), value(value) {}

	String name;
	String value;
};

typedef Vector<DefineArg> DefineVector;

extern DefineVector defineArgs;
extern ArgsVector includePaths;

inline long makeReduceCode( long reduction, bool isShiftReduce )
{
	return ( isShiftReduce ? SHIFT_REDUCE_CODE : REDUCE_CODE ) | 
		( reduction << 2 );
}

struct ProdEl;
struct ProdElList;
struct PdaLiteral;
struct Production;

/* A pointer to this is in struct pda_run, but it's specification is not known by the
 * runtime code. The runtime functions that access it are defined in
 * ctinput.cpp and stubbed in fsmcodegen.cpp */
struct bindings
	: public Vector<parse_tree_t*>
{};

struct ProdListEl { Production *prev, *next; };
struct LelProdListEl { Production *prev, *next; };
typedef Vector< LangEl* > LangElVect;
typedef Vector< ProdEl* > FactorVect;

typedef AvlMap<String, long, ColmCmpStr> StringMap;
typedef AvlMapEl<String, long> StringMapEl;

enum PredType { 
	PredLeft,
	PredRight,
	PredNonassoc,
	PredNone
};

struct PredDecl
{
	PredDecl( TypeRef *typeRef, long predValue )
		: typeRef(typeRef), predValue(predValue)
	{}

	TypeRef *typeRef;
	PredType predType;
	long predValue;

	PredDecl *prev, *next;
};

typedef DList<PredDecl> PredDeclList;

/* Graph dictionary. */
struct Production 
:
	public ProdListEl, public LelProdListEl
{
	Production()
	: 
		prodName(0), prodElList(0), prodCommit(false), redBlock(0),
		prodId(0), prodNum(0), fsm(0), fsmLength(0), uniqueEmptyLeader(0),
		isLeftRec(false), localFrame(0), lhsField(0), predOf(0), dotDotDot(false)
	{}

	static Production* cons( const InputLoc &loc, LangEl *prodName, ProdElList *prodElList, 
			String name, bool prodCommit, CodeBlock *redBlock, int prodId, int prodNum )
	{
		Production *p = new Production;
		p->loc = loc;
		p->prodName = prodName;
		p->_name = name;
		p->prodElList = prodElList;
		p->prodCommit = prodCommit;
		p->redBlock = redBlock;
		p->prodId = prodId;
		p->prodNum = prodNum;
		return p;
	}

	static Production *cons( const InputLoc &loc )
	{
		Production *p = new Production;
		p->loc = loc;
		p->dotDotDot = true;
		return p;
	}

	InputLoc loc;
	LangEl *prodName;
	ProdElList *prodElList;
	String _name;
	bool prodCommit;

	CodeBlock *redBlock;

	int prodId;
	int prodNum;

	PdaGraph *fsm;
	int fsmLength;
	String data;
	LongSet reducesTo;

	LangEl *uniqueEmptyLeader;

	ProdIdSet nonTermFirstSet;
	AlphSet firstSet;
	bool isLeftRec;

	ObjectDef *localFrame;
	ObjectField *lhsField;

	LangEl *predOf;

	UnsignedCharVect copy;
	bool dotDotDot;
};

struct CmpDefById
{
	static int compare( Production *d1, Production *d2 )
	{
		if ( d1->prodId < d2->prodId )
			return -1;
		else if ( d1->prodId > d2->prodId )
			return 1;
		else
			return 0;
	}
};


/* Map dotItems to productions. */
typedef BstMap< int, Production*, CmpOrd<int> > DotItemIndex;
typedef BstMapEl< int, Production*> DotItemIndexEl;

struct ProdList
:
	public DListMel<Production, ProdListEl>
{};

/* A vector of production vectors. Each non terminal can have many productions. */
struct LelProdList
:
	public DListMel<Production, LelProdListEl> 
{};

/* A set of machines made during a closure round. */
typedef Vector< PdaGraph* > Machines;

/* List of language elements. */
typedef DList<LangEl> LelList;

typedef Vector< TokenInstance* > TokenInstanceVect;

struct UniqueType;

typedef Vector<LangEl*> LangElVect;
typedef BstSet<LangEl*> LangElSet;

/* A language element class. Can be a nonTerm or a term. */
struct LangEl : public DListEl<LangEl>
{
	enum Type { Unknown, Term, NonTerm };

	LangEl( Namespace *nspace, const String &name, Type type );
	~LangEl();

	/* The region the language element was defined in. */
	Namespace *nspace;

	String name;
	String lit;

	String fullName;
	String fullLit;

	/* For referencing the type. */
	String refName;

	/* For declaring things inside the type. */
	String declName;

	String xmlTag;

	Type type;
	long id;
	String displayString;
	long numAppearances;
	bool commit;
	bool isIgnore;
	bool reduceFirst;
	bool isLiteral;
	bool isRepeat;
	bool isList;
	bool isOpt;
	bool parseStop;
	bool isEOF;

	/* For a list or a repeat. Defaults to right recursive. */
	bool leftRecursive;

	LangEl *repeatOf;

	/* Productions from the language element if it is a non-terminal. */
	LelProdList prodList;

	TokenDef *tokenDef;
	Production *rootDef;
	LangEl *termDup;
	LangEl *eofLel;

	PdaGraph *pdaGraph;
	struct pda_tables *pdaTables;

	PdaState *startState;

	CodeBlock *transBlock;

	ObjectDef *objectDef;

	long thisSize;
	long ofiOffset;

	long parserId;

	PredType predType;
	long predValue;

	StructDef *contextDef;
	StructDef *contextIn;
	bool noPreIgnore;
	bool noPostIgnore;
	bool isZero;
	RegionSet *regionSet;
};

struct ProdEl
{
	/* Language elements a factor node can be. */
	enum Type {
		LiteralType, 
		ReferenceType
	}; 

	/* Construct with a reference to a var def. */
	ProdEl( Type type, const InputLoc &loc, ObjectField *captureField,
			bool commit, TypeRef *typeRef, int priorVal )
	:
		type(type), 
		production(0),
		captureField(captureField),
		rhsElField(0),
		commit(commit),
		typeRef(typeRef),
		langEl(0),
		priorVal(priorVal)
	{}

	ProdEl( const InputLoc &loc, TypeRef *typeRef )
	:
		type(ReferenceType),
		production(0),
		captureField(0), 
		rhsElField(0),
		commit(false), 
		typeRef(typeRef), 
		langEl(0), 
		priorVal(0)
	{}

	Type type;
	Production *production;
	int pos;
	ObjectField *captureField;
	ObjectField *rhsElField;
	bool commit;
	TypeRef *typeRef;
	LangEl *langEl;
	int priorVal;

	ProdEl *prev, *next;
};

struct ProdElList : public DList<ProdEl>
{
	PdaGraph *walk( Compiler *pd, Production *prod );
};

/* This should be renamed. It is a literal string in a type reference. */
struct PdaLiteral
{
	PdaLiteral( const InputLoc &loc, const String &data )
		: loc(loc), data(data), value(0) { }

	InputLoc loc;
	String data;
	long value;
};

/* The scanner alphabet type. */
struct AlphType
{
	const char *data1;
	const char *data2;
	bool isSigned;
	long long minVal;
	long long maxVal;
	unsigned int size;
};

extern const AlphType colmAlphType;

/* A scanner action. Colm builds its scanners on libfsm, whose Action carries
 * the inline list and the reference counts. The capture mark is colm's own.
 * Every action in the scanner graphs is one of these, so a libfsm Action
 * pointer taken from a graph may be cast back down. */
struct LexAction
:
	public Action
{
	LexAction( const InputLoc &loc, const String &name, InlineList *inlineList )
	:
		Action( loc, std::string( name.data != 0 ? name.data : "" ), inlineList, 0 ),
		markType(MarkNone),
		objField(0),
		markId(-1)
	{}

	LexAction( MarkType markType, long markId )
	:
		Action( InputLoc(), "mark", new InlineList, 0 ),
		markType(markType),
		objField(0),
		markId(markId)
	{}

	static LexAction *cast( Action *action )
		{ return static_cast<LexAction*>( action ); }

	MarkType markType;
	ObjectField *objField;
	long markId;
};

struct VarDef;
struct LexJoin;
struct LexTerm;
struct FactorAug;
struct FactorLabel;
struct FactorRep;
struct FactorNeg;
struct Factor;
struct Literal;
struct Range;
struct RegExpr;
struct ReItem;
struct ReOrBlock;
struct ReOrItem;
struct TokenRegion;


/* Class to collect information about the machine during the 
 * parse of input. */
struct Compiler
{
	/* Create a new parse data object. This is done at the beginning of every
	 * fsm specification. */
	Compiler();
	~Compiler();

	/*
	 * Setting up the graph dict.
	 */

	void compileLiteralTokens();
	void initEmptyScanners();
	void initEmptyScanner( RegionSet *regionSet, TokenRegion *reg );
	void initUniqueTypes();

	/* Initialize a graph dict with the basic fsms. */
	void initGraphDict();
	void createBuiltin( const char *name, BuiltinMachine builtin );

	/* Make a name id in the current name instantiation scope if it is not
	 * already there. */
	void makeNameTree();
	NameInst **makeNameIndex();

	/* Make the graph from a graph dict node. Does minimization. */
	void finishGraphBuild( FsmAp *graph );
	FsmAp *makeAllRegions();
	FsmAp *makeScanner();

	/* Report a failed libfsm operation as a compile error. */
	void fsmFailure( const InputLoc &loc, const FsmRes &res );

	void analyzeGraph( FsmAp *graph );
	void resolvePrecedence( PdaGraph *pdaGraph );
	LangEl *predOf( PdaTrans *trans, long action );
	bool precedenceSwap( long action1, long action2, LangEl *l1, LangEl *l2 );
	bool precedenceRemoveBoth( LangEl *l1, LangEl *l2 );

	void placeFrameFields( ObjectDef *localFrame );
	void placeUserFunction( Function *func, bool isUserIter );
	void placeAllStructObjects();
	void placeAllLanguageObjects();
	void placeAllFrameObjects();
	void placeAllFunctions();

	void initKeyOps();

	/*
	 * Data collected during the parse.
	 */

	/* The state machine library context. Owns the key operators, the
	 * minimization settings and the action and priority ordering counters.
	 * The action list lives on the context. */
	FsmGbl *fsmGbl;
	FsmCtx *fsmCtx;
	ActionList &actionList;

	/* The id of the next label. */
	int nextNameId;

	/* Element type and get key expression. */
	InlineList *getKeyExpr;
	InlineList *accessExpr;
	InlineList *curStateExpr;

	/* Number of errors encountered parsing the fsm spec. */
	int errorCount;

	/* Root of the name tree. */
	NameInst *curNameInst;
	int curNameChild;
	NameVect nameInstList;

	/* The place where resolved epsilon transitions go. These cannot go into
	 * the parse tree because a single epsilon op can resolve more than once
	 * to different nameInsts if the machine it's in is used more than once. */
	NameVect epsilonResolvedLinks;
	int nextEpsilonResolvedLink;

	/* Root of the name tree used for doing local name searches. */
	NameInst *localNameScope;

	void setLmInRetLoc( InlineList *inlineList );
	void initLongestMatchData();

	/* Counter for assigning ids to longest match items. */
	int nextTokenId;

	RegionImplList regionImplList;
	RegionList regionList;
	RegionSetList regionSetList;

	NamespaceList namespaceList;

	Action *newAction( const String &name, InlineList *inlineList );

	Action *setTokStart;
	int setTokStartOrd;

	Action *initActId;
	int initActIdOrd;

	Action *setTokEnd;
	int setTokEndOrd;

	CodeBlock *rootCodeBlock;

	UniqueType *mainReturnUT;

	CharVectVect streamFileNames;

	/* CONTEXT FREE */
	ProdElList *makeProdElList( LangEl *langEl );
	void wrapNonTerminals();
	void makeDefinitionNames();
	void noUndefindLangEls();
	void declareBaseLangEls();
	void makeLangElIds();
	void makeStructElIds();
	void makeLangElNames();
	void makeTerminalWrappers();
	void makeEofElements();
	void makeIgnoreCollectors();
	void resolvePrecedence();
	void resolveReductionActions();
	void checkExports();
	void findReductionActionProds();
	void resolveReducers();

	Production *findProductionByLabel( LangEl *langEl, String label );

	void declarePass();
	void resolvePass();

	/* Parser generation. */
	void advanceReductions( PdaGraph *pdaGraph );
	void sortActions( PdaGraph *pdaGraph );
	void addDupTerms( PdaGraph *pdaGraph );
	void linkExpansions( PdaGraph *pdaGraph );
	void lalr1FollowEpsilonOp( PdaGraph *pdaGraph );

	void transferCommits( PdaGraph *pdaGraph, PdaTrans *trans, PdaState *state, long prodId );

	void lalr1AddFollow2( PdaGraph *pdaGraph, PdaTrans *trans, FollowToAdd &followKeys );
	void lalr1AddFollow1( PdaGraph *pdaGraph, PdaState *state );

	void lalr1AddFollow2( PdaGraph *pdaGraph, PdaTrans *trans, long followKey, long prior );
	void lalr1AddFollow1( PdaGraph *pdaGraph, PdaTrans *trans );

	void lalr1AddFollowSets( PdaGraph *pdaGraph, LangElSet &parserEls );

	void lr0BringInItem( PdaGraph *pdaGraph, PdaState *dest, PdaState *prodState, 
			PdaTrans *expandFrom, Production *prod );
	void lr0InvokeClosure( PdaGraph *pdaGraph, PdaState *state );
	void lr0CloseAllStates( PdaGraph *pdaGraph );

	void lalr1GenerateParser( PdaGraph *pdaGraph, LangElSet &parserEls );

	void reduceActions( PdaGraph *pdaGraph );

	bool makeNonTermFirstSetProd( Production *prod, PdaState *state );
	void makeNonTermFirstSets();

	bool makeFirstSetProd( Production *prod, PdaState *state );
	void makeFirstSets();

	int findIndexOff( struct pda_tables *pdaTables, PdaGraph *pdaGraph,
			PdaState *state, int &currLen );
	void trySetTime( PdaTrans *trans, long code, long &time );
	void addRegion( PdaState *tabState, PdaTrans *pdaTrans, long pdaKey,
			bool noPreIgnore, bool noPostIgnore );
	PdaState *followProd( PdaState *tabState, PdaState *prodState );
	void findFollow( AlphSet &result, PdaState *overTab, 
			PdaState *overSrc, Production *parentDef );
	void pdaActionOrder( PdaGraph *pdaGraph, LangElSet &parserEls );
	void pdaOrderFollow( LangEl *rootEl, PdaState *tabState, 
			PdaTrans *tabTrans, PdaTrans *srcTrans,
			Production *parentDef, Production *definition, long &time );
	void pdaOrderProd( LangEl *rootEl, PdaState *tabState, 
			PdaState *srcState, Production *parentDef, long &time );
	void analyzeMachine( PdaGraph *pdaGraph, LangElSet &parserEls );

	void makeProdFsms();
	void insertUniqueEmptyProductions();
	void printNonTermFirstSets();
	void printFirstSets();

	LangEl *makeRepeatProd( const InputLoc &loc, Namespace *nspace,
			const String &repeatName, UniqueType *ut, bool left );
	LangEl *makeListProd( const InputLoc &loc, Namespace *nspace,
			const String &listName, UniqueType *ut, bool left );
	LangEl *makeOptProd( const InputLoc &loc, Namespace *nspace,
			const String &optName, UniqueType *ut );
	void resolveProdEl( ProdEl *prodEl );
	void resolveProductionEls();

	void addMatchText( ObjectDef *frame, LangEl *lel );
	void addMatchLength( ObjectDef *frame, LangEl *lel );
	void addInput( ObjectDef *frame );
	void addThis( ObjectDef *frame, StructDef *context );
	void addTransTokVar( ObjectDef *frame, LangEl *lel );
	void addProdRHSVars( ObjectDef *localFrame, ProdElList *prodElList );
	void addProdRedObjectVar( ObjectDef *localFrame, LangEl *langEl );
	void addProdObjects();

	void addProdRHSLoads( Production *prod, CodeVect &code, long &insertPos );
	void addProdLHSLoad( Production *prod, CodeVect &code, long &insertPos );
	void addPushBackLHS( Production *prod, CodeVect &code, long &insertPos );

	void prepGrammar();
	struct pda_run *parsePattern( program_t *prg, tree_t **sp, const InputLoc &loc,
			int parserId, struct input_impl *sourceStream );
	void parsePatterns();

	void collectParserEls( LangElSet &parserEls );
	void makeParser( LangElSet &parserEls );
	PdaGraph *makePdaGraph( BstSet<LangEl*> &parserEls  );
	struct pda_tables *makePdaTables( PdaGraph *pdaGraph );

	void fillInPatterns( program_t *prg );
	void makeRuntimeData();

	/* Generate and write out the fsm. */
	void generateGraphviz();

	void verifyParseStopGrammar( LangEl *langEl, PdaGraph *pdaGraph );
	void computeAdvanceReductions( LangEl *langEl, PdaGraph *pdaGraph );

	void initListFieldVal( GenericType *gen, const char *name, int offset );

	void initListFields( GenericType *gen );
	void initListFunctions( GenericType *gen );

	void initMapElKey( GenericType *gen, const char *name, int offset );

	void initMapFields( GenericType *gen );
	void initMapFunctions( GenericType *gen );

	void initVectorFunctions( GenericType *gen );
	void initParserField( GenericType *gen, const char *name,
			int offset, TypeRef *typeRef );
	void initParserFunctions( GenericType *gen );
	void initParserFields( GenericType *gen );

	void addStdin();
	void addStdout();
	void addStderr();
	void addArgv();
	void addStds();
	void addError();
	void addDefineArgs();
	int argvOffset();
	int arg0Offset();
	int stdsOffset();
	void makeDefaultIterators();
	void addLengthField( ObjectDef *objDef, code_t getLength );
	ObjectDef *findObject( const String &name );
	void resolveListElementOf( ObjectDef *container, ObjectDef *obj, ElementOf *elof );
	void resolveMapElementOf( ObjectDef *container, ObjectDef *obj, ElementOf *elof );
	void resolveElementOf( ObjectDef *obj );
	void makeFuncVisible( Function *func, bool isUserIter );
	void makeInHostVisible( Function *func );

	void declareFunction( Function *func );
	void declareReductionCode( Production *prod );
	void declareTranslateBlock( LangEl *langEl );
	void declarePreEof( TokenRegion *region );
	void declareRootBlock();
	void declareByteCode();

	void resolveFunction( Function *func );
	void resolveInHost( Function *func );
	void resolvePreEof( TokenRegion *region );
	void resolveRootBlock();
	void resolveTranslateBlock( LangEl *langEl );
	void resolveReductionCode( Production *prod );
	void resolveParseTree();

	void compileFunction( Function *func, CodeVect &code );
	void compileFunction( Function *func );
	void compileUserIter( Function *func, CodeVect &code );
	void compileUserIter( Function *func );
	void compilePreEof( TokenRegion *region );
	void compileRootBlock();
	void compileTranslateBlock( LangEl *langEl );
	void findLocals( ObjectDef *localFrame, CodeBlock *block );
	void makeProdCopies( Production *prod );
	void compileReductionCode( Production *prod );
	void removeNonUnparsableRepls();
	void compileByteCode();

	void resolveUses();
	void generateOutput( long activeRealm, bool includeCommit );
	void compile();

	void openNameSpace( ostream &out, Namespace *nspace );
	void closeNameSpace( ostream &out, Namespace *nspace );
	void refNameSpace( LangEl *lel, Namespace *nspace );
	void generateExports();
	void generateExportsImpl();

	struct local_info *makeLocalInfo( Locals &locals );
	short *makeTrees( ObjectDef *objectDef, int &numTrees );
	short *makeStructs( ObjectDef *objectDef, int &numStructs );
	short *makeWeaks( ObjectDef *objectDef, int &numWeaks );

	/* 
	 * Graphviz Generation
	 */
	void writeTransList( PdaState *state );
	void writeDotFile( PdaGraph *graph );
	void writeDotFile( );
	
	/*
	 * EBNF Generation
	 */
	void writeEbnfTokens();
	void writeEbnfProduction( Production *prod );
	void writeEbnfLangEl( LangEl *lel );
	void writeEbnfFile();

	/*
	 * Data collected during the parse.
	 */

	LelList langEls;
	StructElList structEls;
	ProdList prodList;

	/* Dumping. */
	DotItemIndex dotItemIndex;

	PredDeclList predDeclList;

	/* The name of the file the fsm is from, and the spec name. */
	// EXISTS IN RL: char *fileName; 
	String parserName;
	// EXISTS IN RL: InputLoc sectionLoc;

	/* How to access the instance data. */
	String access;

	/* The name of the token structure. */
	String tokenStruct;

	GenericType *anyList;
	GenericType *anyMap;
	GenericType *anyVector;

	LangEl *ptrLangEl;
	LangEl *strLangEl;
	LangEl *anyLangEl;
	LangEl *rootLangEl;
	LangEl *noTokenLangEl;
	LangEl *eofLangEl;
	LangEl *errorLangEl;
	LangEl *ignoreLangEl;

	Namespace *rootNamespace;

	int nextLelId;
	int firstNonTermId;
	int firstStructElId;
	int structInbuiltId;
	int structInputId;
	int structStreamId;

	LangEl **langElIndex;
	PdaState *actionDestState;
	DefSetSet prodSetSet;

	Production **prodIdIndex;
	AlphSet literalSet;

	PatList patternList;
	ConsList replList;
	ParserTextList parserTextList;

	StructDef *global;
	StructEl *globalSel;
	ObjectDef *globalObjectDef;
	ObjectField *arg0;
	ObjectField *argv;
	ObjectField *stds;
	StructDef *argvEl;
	StructEl *argvElSel;
	StructEl *stdsElSel;

	StructDef *input;
	StructDef *stream;
	StructEl *inputSel;
	StructEl *streamSel;

	VectorTypeIdMap vectorTypeIdMap;

	UniqueType *findUniqueType( enum TYPE typeId );
	UniqueType *findUniqueType( enum TYPE typeId, LangEl *langEl );
	UniqueType *findUniqueType( enum TYPE typeId, IterDef *iterDef );
	UniqueType *findUniqueType( enum TYPE typeId, StructEl *structEl );
	UniqueType *findUniqueType( enum TYPE typeId, GenericType *generic );
	UniqueType *findUniqueType( enum TYPE typeId, UniqueType *target );

	UniqueGeneric *findUniqueGeneric( UniqueGeneric::Type type,
			UniqueType *utKey, UniqueType *utValue );
	UniqueGeneric *findUniqueGeneric( UniqueGeneric::Type type,
			UniqueType *utValue );

	UniqueType *uniqueTypeNil;
	UniqueType *uniqueTypeVoid;
	UniqueType *uniqueTypePtr;
	UniqueType *uniqueTypeBool;
	UniqueType *uniqueTypeInt;
	UniqueType *uniqueTypeStr;
	UniqueType *uniqueTypeIgnore;
	UniqueType *uniqueTypeAny;

	UniqueType *uniqueTypeInput;
	UniqueType *uniqueTypeStream;

	UniqueTypeMap uniqeTypeMap;
	UniqueRepeatMap uniqeRepeatMap;
	UniqueGenericMap uniqueGenericMap;

	void declareGlobalFunctions();
	void declareGlobalFields();
	void declareStrFields();

	void declareInputFields();

	void declareStreamField( ObjectDef *objDef, code_t getLength );
	void declareStreamFields();

	void declareIntFields();
	void declareTokenFields();

	ObjectDef *intObj;
	ObjectDef *strObj;
	ObjectDef *inputObj;
	ObjectDef *streamObj;

	struct fsm_tables *fsmTables;
	struct colm_sections *runtimeData;

	int nextPatConsId;
	int nextGenericId;

	FunctionList functionList;
	FunctionList inHostList;
	int nextFuncId;
	int nextHostId;

	enum CompileContext {
		CompileTranslation,
		CompileReduction,
		CompileFunction,
		CompileRoot,
		CompilePreEof
	};

	CompileContext compileContext;
	LongVect returnJumps;
	LongVect breakJumps;
	Function *curFunction;

	/* For stack unwinding. Used at exits, returns, iterator destroy, etc. */
	CodeVect unwindCode;

	/* An entry of the record of the words that the code compiled so far has
	 * pushed and not yet consumed. */
	struct ExprWord
	{
		enum Kind {
			/* A word that holds a reference to a tree, or nil. */
			Tree,

			/* An int, a bool, or another word that owns nothing. */
			Value,

			/* A struct, list, map, parser or stream. */
			Struct,

			/* A struct that a parse has under it: the parser, which FN_EXIT
			 * pops itself after the action it unwinds. */
			Parser,

			/* A weak parameter's argument slot: a cell, or nil. */
			Weak,

			/* Words that own nothing: a ref, or the refs of a qualifier. */
			Plain,

			/* A call's arguments, which IN_PREP_ARGS pushed: its slots, and
			 * the saved call_args under them. */
			Area
		};

		ExprWord( Kind kind, long words )
			: kind(kind), words(words) {}

		/* How many words it is on the stack. */
		long stackWords() const
			{ return kind == Area ? words + 1 : words; }

		Kind kind;

		/* Plain: how many words. Area: how many slots. Otherwise 1. */
		long words;

		/* Area: what each slot holds. Slot 0 is the top word. */
		Vector<Kind> slots;
	};

	/* The record itself, the top word last. Each call, parse and exit writes
	 * pops for the words into its unwind code, so an unwind through it pops
	 * each as what it is. */
	Vector<ExprWord*> exprWords;

	/* The innermost for loop of the code being compiled, or 0 outside any
	 * loop. The words of an expression lie on what its iterator left. */
	ObjectField *unwindLoop;

	/* A root that a loan is on, and whether the loan on it has ended: its
	 * root lent, moved, gone with a parser, or given another object. An own
	 * loan is on the running context, read by the parse's own code through
	 * a context variable's name or this, or got from a call, a parse or a
	 * parser it gives this: it ends as any loan does, but where the parse's
	 * own code puts it isn't checked. */
	enum LoanEnd { NotEnded, EndLent, EndMoved, EndWithParser, EndGiven };
	struct LoanRoot
	{
		ObjectField *root;
		LoanEnd end;
		InputLoc endLoc;
		bool own;
	};

	/* What the code being compiled has done to a context object, held by a
	 * root, and to a parser variable lent one, and which locals are unique,
	 * free to move into a context object (requirement 12): see
	 * doc/colm/design/context-ownership-design.md. A root is a local
	 * variable or a parameter, or the running context (var 0), which this
	 * and the context's variables named alone reach. A root or a parser
	 * variable with no entry is the code's to use. */
	struct Own
	{
		enum Kind
		{
			/* The root, lent to a parse for its statement, to the parser
			 * variable parser until its finish(), or to a user iterator for
			 * its loop. */
			LentToParse, LentToParser, LentToLoop,

			/* The root, its object put into another place, or gone with a
			 * parser for good. */
			Moved, MovedWithParser,

			/* The parser variable var, finished. */
			Finished,

			/* The local var has held only a new object since it was given
			 * one, used only through ->. */
			Unique,

			/* The local var, which holds a loan on the roots in loans. */
			Loan
		};

		/* The root or the parser variable, and where it was lent, moved,
		 * finished or given its new object. LentToParser: the parser
		 * variable, and whether what was lent is a field of the root.
		 * LentToLoop: the iterator. Loan: where the loan was made. The loop
		 * depth the entry was made at, which only Unique reads. */
		ObjectField *var;
		Kind kind;
		InputLoc loc;
		ObjectField *parser;
		bool field;
		String iter;
		int depth;

		/* Loan: the roots the variable is a loan on, and whether it is held:
		 * it holds only what they hold, or new objects, so it can go back
		 * in. Finished: the roots the parser was lent, which its tree is a
		 * loan on. */
		Vector<LoanRoot> loans;
		bool held;

		/* Finished: on some path only, an if's other side having left the
		 * variable a parser it wasn't lent anything for. */
		bool partial;
	};
	Vector<Own> owns;
	int loopDepth;

	/* The ownership state at each break of the innermost loop being
	 * compiled: the loop leaves with it, or with the state its test left. */
	Vector< Vector<Own> > breakOwns;

	/* The parser variable that the new parser being compiled goes into, and
	 * what its new lends it, once the assignment has ended what the variable
	 * had. */
	ObjectField *newParserVar;
	bool newParserLent;
	ObjectField *newParserRoot;
	InputLoc newParserLoc;
	bool newParserField;

	/* A store through a context reference is being compiled: the root of
	 * the reference, and the context object it goes into. Or, with
	 * ctxStoreUnique, a store through a unique local, the root. Or a store
	 * through a loan that may not be on that root alone, through the local
	 * ctxStoreLoan names. */
	bool ctxStore;
	ObjectField *ctxStoreRoot;
	String ctxStoreName;
	bool ctxStoreUnique;
	String ctxStoreLoan;

	/* A send's target is being loaded; the send's value, its parser, goes
	 * nowhere; the code being compiled is thrown away, so nothing it does is
	 * recorded; a value is read in place, which notes no take of a global
	 * and leaves a unique local it comes out of unique; a call's value goes
	 * nowhere; the arguments being made go into what the call is on, or to a
	 * host function. */
	bool sendTarget;
	bool sendDropped;
	int throwaway;
	bool valueInPlace;
	bool callDropped;
	bool argsGoIn;

	Own *findOwn( ObjectField *var );
	Own *findLoan( ObjectField *var );
	void removeOwn( ObjectField *var );
	void addOwn( ObjectField *var, Own::Kind kind, const InputLoc &loc,
			ObjectField *parser = 0 );
	void addLoan( ObjectField *var, const Vector<ObjectField*> &roots,
			const Vector<bool> &own, bool held, const InputLoc &loc );
	void endLoans( ObjectField *root, LoanEnd how, const InputLoc &loc );
	bool lentToParser( ObjectField *parser );
	void releaseParser( ObjectField *parser );
	void finishParser( ObjectField *parser, const InputLoc &loc );
	void mergeOwns( const Vector<Own> &other );
	void endScopeOwns( NameScope *scope, bool within );
	void checkLoopOwns( const Vector<Own> &start, const InputLoc &loopLoc );
	void leaveLoop( const Vector<Own> &test, const Vector<Own> &end, NameScope *scope );
	bool uniqueHere( ObjectField *var );
	void endUnique( ObjectField *var );
	void checkLentCalls();
	void checkLoanArgs();

	ObjectField *makeDataEl();
	ObjectField *makeFileEl();
	ObjectField *makeLineEl();
	ObjectField *makeColEl();
	ObjectField *makePosEl();

	IterDef *findIterDef( IterDef::Type type, GenericType *generic );
	IterDef *findIterDef( IterDef::Type type, Function *func );
	IterDef *findIterDef( IterDef::Type type );
	IterDefSet iterDefSet;

	enum GeneratesType { GenToken, GenIgnore, GenCfl };

	int nextObjectId;
	GeneratesType generatesType;
	bool generatesIgnore;

	StringMap literalStrings;

	long nextFrameId;
	long nextParserId;

	ObjectDef *rootLocalFrame;

	bool revertOn;

	/* Where a write through a ref can lead, for the check that a ref
	 * parameter given a copy only reads it. When *to is set, *from is. */
	struct RefFlow
	{
		bool *from;
		bool *to;
	};

	/* A copy, of a global, a struct's field or a context's variable, given
	 * to param of func, or walked by the loop with loopVar. */
	struct RefCopy
	{
		InputLoc loc;
		long argPos;
		Function *func;
		ObjectField *param;
		ObjectField *loopVar;
	};

	Vector<RefFlow> refFlows;
	Vector<RefCopy> refCopies;

	void refFlow( bool *from, bool *to );
	void checkRefCopies();

	/* The block being compiled, if it is an action's, a preeof block's, a
	 * function's or an iterator's. The types that restartable parsers
	 * parse, and the count of the places compiled so far where other code
	 * runs (countOtherCode()), or a call changes what it is called on
	 * (evaluateCall()). */
	CodeBlock *curBlock;
	LangElSet restartTypes;
	long otherCodeRuns;
	void countOtherCode();

	/* The tree types that an attribute of theirs, or of a tree below them,
	 * can hold a list, map, parser, stream or struct in. */
	LangElSet refTrees;
	bool refTreesFound;
	bool treeHoldsRef( LangEl *lel );

	void checkRestartable();

	/* A make_token argument after the id and the text whose type is a
	 * struct or a generic, kept as it is compiled, for checkStrongCycles():
	 * its type, and where the make_token is. */
	struct MakeTokenArg
	{
		InputLoc loc;
		UniqueType *ut;
	};

	Vector<MakeTokenArg> makeTokenArgs;

	void checkStrongCycles();

	LexReducer *reducer;

	PdaGraph *pdaGraph;
	struct pda_tables *pdaTables;

	long predValue;
	long nextMatchEndNum;

	TypeRef *argvTypeRef;
	TypeRef *stdsTypeRef;

	bool inContiguous;
	int contiguousOffset;
	int contiguousStretch;

	void declareReVars();

	void initReductionNeeds( Reduction *reduction );

	void findRhsRefs( bool &lhsUsed, Vector<ProdEl*> &rhsUsed, Vector<ProdEl*> &treeUsed,
			Vector<ProdEl*> &locUsed, Reduction *reduction, Production *production,
			const ReduceTextItemList &list );

	void computeNeeded( Reduction *reduction, Production *production,
			const ReduceTextItemList &list );
	void computeNeeded();

	void loadRefs( Reduction *reduction, Production *production,
			const ReduceTextItemList &list, bool read );

	void writePostfixReduce( Reduction *reduction );
	void writeParseReduce( Reduction *reduction );

	void writeParseReduce();
	void writePostfixReduce();

	void writeHostCall();
	void writeNeeds();
	void writeCommit();
	void writeReduceStructs();
	void writeReduceDispatchers();
	void writeUnescape();

	void writeLhsRef( Production *production, ReduceTextItem *i );
	void writeRhsRef( Production *production, ReduceTextItem *i );
	void writeTreeRef( Production *production, ReduceTextItem *i );
	void writeRhsLoc( Production *production, ReduceTextItem *i, long pos );
	void writeRhsLoc( Production *production, ReduceTextItem *i );
	void writeHostItemList( Production *production, const ReduceTextItemList &list );
	void writeCommitStub();
};

Key makeFsmKeyHex( char *str, const InputLoc &loc, Compiler *pd );
Key makeFsmKeyDec( char *str, const InputLoc &loc, Compiler *pd );
Key makeFsmKeyNum( char *str, const InputLoc &loc, Compiler *pd );
Key makeFsmKeyChar( char c, Compiler *pd );
void makeFsmKeyArray( Key *result, char *data, int len, Compiler *pd );
void makeFsmUniqueKeyArray( KeySet &result, char *data, int len, 
		bool caseInsensitive, Compiler *pd );
FsmAp *makeBuiltin( BuiltinMachine builtin, Compiler *pd );

struct ColmParser;

typedef AvlMap<String, ColmParser *, ColmCmpStr> ParserDict;
typedef AvlMapEl<String, ColmParser *> ParserDictEl;

LangEl *declareLangEl( Compiler *pd, Namespace *nspace,
		const String &data, LangEl::Type type );
LangEl *addLangEl( Compiler *pd, Namespace *nspace,
		const String &data, LangEl::Type type );

StructEl *declareStruct( Compiler *pd, Namespace *nspace,
		const String &data, StructDef *context );

void declareTypeAlias( Compiler *pd, Namespace *nspace,
		const String &data, TypeRef *typeRef );

LangEl *findType( Compiler *pd, Namespace *nspace, const String &data );

ObjectMethod *initFunction( UniqueType *retType, ObjectDef *obj, 
		ObjectMethod::Type type, const String &name, int methIdWV, int methIdWC,
		bool isConst, bool useFnInstr = false, GenericType *useGeneric = 0 );

ObjectMethod *initFunction( UniqueType *retType, ObjectDef *obj, 
		ObjectMethod::Type type, const String &name, int methIdWV, int methIdWC,
		UniqueType *arg1, bool isConst, bool useFnInstr = false,
		GenericType *useGeneric = 0 );

ObjectMethod *initFunction( UniqueType *retType, ObjectDef *obj, 
		ObjectMethod::Type type, const String &name, int methIdWV, int methIdWC, 
		UniqueType *arg1, UniqueType *arg2, bool isConst,
		bool useFnInstr = false, GenericType *useGeneric = 0 );

ObjectMethod *initFunction( UniqueType *retType, Namespace *nspace, ObjectDef *obj, 
		ObjectMethod::Type type, const String &name, int methIdWV, int methIdWC,
		bool isConst, bool useFnInstr = false, GenericType *useGeneric = 0 );

ObjectMethod *initFunction( UniqueType *retType, Namespace *nspace, ObjectDef *obj, 
		ObjectMethod::Type type, const String &name, int methIdWV, int methIdWC,
		UniqueType *arg1, bool isConst, bool useFnInstr = false,
		GenericType *useGeneric = 0 );

ObjectMethod *initFunction( UniqueType *retType, Namespace *nspace, ObjectDef *obj, 
		ObjectMethod::Type type, const String &name, int methIdWV, int methIdWC, 
		UniqueType *arg1, UniqueType *arg2, bool isConst,
		bool useFnInstr = false, GenericType *useGeneric = 0 );

extern "C" struct input_impl *colm_impl_new_pat( char *name, struct Pattern *pattern );
extern "C" struct input_impl *colm_impl_new_cons( char *name, struct Constructor *constructor );

#endif /* _COLM_PARSEDATA_H */

