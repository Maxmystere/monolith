// Automation coverage for project find_references. It used to read the index's
// dependencies table, which only a full index writes, so assets added or re-saved
// after that index reported no edges. It now reads the live Asset Registry.
//
// The fixtures are stock engine assets: /Engine content is outside the default
// index scope, so a correct answer here can only come from the registry. The
// registry itself is the oracle, so the test does not hard-code an engine
// version's dependency list.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "AssetRegistry/IAssetRegistry.h"
#include "Dom/JsonObject.h"
#include "MonolithToolRegistry.h"

namespace MonolithProjectFindReferencesTestDetail
{
	// A stock static mesh, present in every UE5 install. Its dependencies are taken
	// from the registry rather than named here.
	const TCHAR* MeshPackage = TEXT("/Engine/BasicShapes/Cube");

	FMonolithActionResult RunFindReferences(const FString& AssetPath)
	{
		TSharedPtr<FJsonObject> Params = MakeShared<FJsonObject>();
		Params->SetStringField(TEXT("asset_path"), AssetPath);
		return FMonolithToolRegistry::Get().ExecuteAction(TEXT("project"), TEXT("find_references"), Params);
	}

	// "path|type" for every row of references.<Field>.
	TSet<FString> Rows(const FMonolithActionResult& Result, const TCHAR* Field, TMap<FString, FString>* OutClassByPath = nullptr)
	{
		TSet<FString> Out;
		const TSharedPtr<FJsonObject>* Refs = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
		if (!Result.Result.IsValid()
			|| !Result.Result->TryGetObjectField(TEXT("references"), Refs)
			|| !(*Refs)->TryGetArrayField(Field, Array))
		{
			return Out;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Array)
		{
			const TSharedPtr<FJsonObject> Row = Value->AsObject();
			const FString Path = Row->GetStringField(TEXT("path"));
			Out.Add(Path + TEXT("|") + Row->GetStringField(TEXT("type")));
			if (OutClassByPath)
			{
				OutClassByPath->Add(Path, Row->GetStringField(TEXT("class")));
			}
		}
		return Out;
	}

	TSet<FString> RegistryRows(const FName Package, bool bReferencers)
	{
		using namespace UE::AssetRegistry;
		IAssetRegistry& AR = IAssetRegistry::GetChecked();
		TSet<FString> Out;
		for (const EDependencyQuery Strength : { EDependencyQuery::Hard, EDependencyQuery::Soft })
		{
			TArray<FName> Names;
			if (bReferencers)
			{
				AR.GetReferencers(Package, Names, EDependencyCategory::Package, Strength);
			}
			else
			{
				AR.GetDependencies(Package, Names, EDependencyCategory::Package, Strength);
			}
			for (const FName& Name : Names)
			{
				Out.Add(Name.ToString() + (Strength == EDependencyQuery::Hard ? TEXT("|Hard") : TEXT("|Soft")));
			}
		}
		return Out;
	}

	bool SameSet(const TSet<FString>& A, const TSet<FString>& B)
	{
		return A.Num() == B.Num() && A.Includes(B);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMonolithProjectFindReferencesRegistryTest,
	"Monolith.Index.FindReferences.MatchesAssetRegistry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonolithProjectFindReferencesRegistryTest::RunTest(const FString& Parameters)
{
	using namespace MonolithProjectFindReferencesTestDetail;

	const FMonolithActionResult Mesh = RunFindReferences(MeshPackage);
	if (!TestTrue(TEXT("find_references on an engine mesh returns success"), Mesh.bSuccess))
	{
		AddError(Mesh.ErrorMessage);
		return false;
	}

	TMap<FString, FString> ClassByPath;
	const TSet<FString> DependsOn = Rows(Mesh, TEXT("depends_on"), &ClassByPath);
	TestTrue(TEXT("depends_on equals the registry's hard + soft package dependencies"),
		SameSet(DependsOn, RegistryRows(FName(MeshPackage), /*bReferencers=*/false)));
	AddInfo(FString::Printf(TEXT("%s depends_on: %s"), MeshPackage, *FString::Join(DependsOn.Array(), TEXT(", "))));

	// Split the rows: /Script modules carry no class, asset packages do.
	FString AssetDependency;
	bool bHasScript = false;
	for (const TPair<FString, FString>& Pair : ClassByPath)
	{
		if (Pair.Key.StartsWith(TEXT("/Script/")))
		{
			bHasScript = true;
			TestTrue(TEXT("a /Script package has an empty class"), Pair.Value.IsEmpty());
		}
		else if (AssetDependency.IsEmpty() && !Pair.Value.IsEmpty())
		{
			AssetDependency = Pair.Key;
		}
	}
	TestTrue(TEXT("depends_on lists /Script module dependencies"), bHasScript);
	if (!TestFalse(TEXT("depends_on lists an asset dependency with its class"), AssetDependency.IsEmpty()))
	{
		return false;
	}

	// The reverse edge: the dependency lists the mesh among its referencers.
	const FMonolithActionResult Target = RunFindReferences(AssetDependency);
	if (!TestTrue(TEXT("find_references on the dependency returns success"), Target.bSuccess))
	{
		AddError(Target.ErrorMessage);
		return false;
	}
	const TSet<FString> ReferencedBy = Rows(Target, TEXT("referenced_by"));
	TestTrue(TEXT("referenced_by equals the registry's hard + soft package referencers"),
		SameSet(ReferencedBy, RegistryRows(FName(*AssetDependency), /*bReferencers=*/true)));
	TestTrue(TEXT("the dependency is referenced by the mesh"),
		ReferencedBy.Contains(FString(MeshPackage) + TEXT("|Hard")) || ReferencedBy.Contains(FString(MeshPackage) + TEXT("|Soft")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMonolithProjectFindReferencesPathFormsTest,
	"Monolith.Index.FindReferences.PathForms",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonolithProjectFindReferencesPathFormsTest::RunTest(const FString& Parameters)
{
	using namespace MonolithProjectFindReferencesTestDetail;

	const FMonolithActionResult ByPackage = RunFindReferences(MeshPackage);
	const FMonolithActionResult ByObject = RunFindReferences(FString(MeshPackage) + TEXT(".Cube"));
	if (!TestTrue(TEXT("package path and object path both succeed"), ByPackage.bSuccess && ByObject.bSuccess))
	{
		return false;
	}
	TestTrue(TEXT("an object path gives the same depends_on as its package path"),
		SameSet(Rows(ByPackage, TEXT("depends_on")), Rows(ByObject, TEXT("depends_on"))));

	const FMonolithActionResult Missing = RunFindReferences(TEXT("/Game/MonolithNoSuchFolder/NoSuchAsset"));
	TestFalse(TEXT("an unknown package is an error, not an empty success"), Missing.bSuccess);
	TestTrue(TEXT("the error names the missing asset"), Missing.ErrorMessage.Contains(TEXT("NoSuchAsset")));
	return true;
}

#endif
