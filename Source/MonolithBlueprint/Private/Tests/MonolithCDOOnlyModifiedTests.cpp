// =============================================================================
// MonolithCDOOnlyModifiedTests.cpp
//
// blueprint get_cdo_properties with only_modified.
//
//   - Monolith.Blueprint.CDOOnlyModified.Blueprint
//       an Actor Blueprint with one inherited default changed (InitialLifeSpan) and one
//       variable of its own: both come back, compared to the AActor CDO, and an
//       untouched inherited property (bCanBeDamaged) does not.
//   - Monolith.Blueprint.CDOOnlyModified.Unchanged
//       the same Blueprint with no inherited default changed does not return it.
//   - Monolith.Blueprint.CDOOnlyModified.BlueprintParent
//       a child of that Blueprint is compared to its Blueprint parent, not to AActor.
//   - Monolith.Blueprint.CDOOnlyModified.FixedArray
//       a non-Blueprint asset (UCurveVector, FRichCurve FloatCurves[3]) is compared to its
//       class CDO, and a change in element 1 only is seen and returned in 'elements'.
//   - Monolith.Blueprint.CDOOnlyModified.PropertyNames
//       a requested name that is unmodified is listed as unmodified, not as missing.
// =============================================================================

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"
#include "Misc/Guid.h"
#include "Misc/ScopeExit.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

#include "Curves/CurveVector.h"
#include "EdGraphSchema_K2.h"
#include "Engine/Blueprint.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "GameFramework/Actor.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "UObject/Package.h"

#include "MonolithToolRegistry.h"

namespace MonolithCDOOnlyModifiedTests
{
	static const TCHAR* OwnVariable = TEXT("OnlyModifiedRange");

	static FString MakeAssetName(const TCHAR* Prefix)
	{
		return FString::Printf(TEXT("%s_OnlyModifiedFixture_%s"), Prefix, *FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(8));
	}

	static FString MakePackagePath(const FString& Name)
	{
		return FString::Printf(TEXT("/Game/Tests/Monolith/CDOOnlyModified/%s"), *Name);
	}

	/** An in-memory Blueprint, with one variable of its own when VariableName is set. */
	struct FFixture
	{
		UPackage* Package = nullptr;
		UBlueprint* BP = nullptr;
		FString Path;

		explicit FFixture(UClass* ParentClass = AActor::StaticClass(), const TCHAR* VariableName = OwnVariable)
		{
			const FString Name = MakeAssetName(TEXT("BP"));
			Path = MakePackagePath(Name);
			Package = CreatePackage(*Path);
			BP = FKismetEditorUtilities::CreateBlueprint(ParentClass, Package, FName(*Name),
				BPTYPE_Normal, UBlueprint::StaticClass(), UBlueprintGeneratedClass::StaticClass());

			if (VariableName)
			{
				FEdGraphPinType Type;
				Type.PinCategory = UEdGraphSchema_K2::PC_Real;
				Type.PinSubCategory = UEdGraphSchema_K2::PC_Double;
				FBlueprintEditorUtils::AddMemberVariable(BP, VariableName, Type);
			}
			FKismetEditorUtilities::CompileBlueprint(BP);
		}

		~FFixture()
		{
			if (BP) { BP->ClearFlags(RF_Standalone | RF_Public); BP->MarkAsGarbage(); }
			if (Package) { Package->SetDirtyFlag(false); Package->MarkAsGarbage(); }
		}

		AActor* CDO() const
		{
			return BP && BP->GeneratedClass ? Cast<AActor>(BP->GeneratedClass->GetDefaultObject()) : nullptr;
		}
	};

	static TSharedPtr<FJsonObject> Read(FAutomationTestBase& Test, const FString& AssetPath, const TArray<FString>& PropertyNames = {})
	{
		TSharedPtr<FJsonObject> Params = MakeShared<FJsonObject>();
		Params->SetStringField(TEXT("asset_path"), AssetPath);
		Params->SetBoolField(TEXT("only_modified"), true);
		if (PropertyNames.Num() > 0)
		{
			TArray<TSharedPtr<FJsonValue>> Values;
			for (const FString& Name : PropertyNames)
			{
				Values.Add(MakeShared<FJsonValueString>(Name));
			}
			Params->SetArrayField(TEXT("property_names"), Values);
		}
		const FMonolithActionResult R = FMonolithToolRegistry::Get().ExecuteAction(TEXT("blueprint"), TEXT("get_cdo_properties"), Params);
		Test.TestTrue(FString::Printf(TEXT("get_cdo_properties succeeds (%s)"), *R.ErrorMessage), R.bSuccess && R.Result.IsValid());
		return R.bSuccess && R.Result.IsValid() ? R.Result : MakeShared<FJsonObject>();
	}

	static TSharedPtr<FJsonObject> FindProperty(const TSharedPtr<FJsonObject>& Result, const TCHAR* Name)
	{
		const TArray<TSharedPtr<FJsonValue>>* Props = nullptr;
		if (Result->TryGetArrayField(TEXT("properties"), Props))
		{
			for (const TSharedPtr<FJsonValue>& Prop : *Props)
			{
				if (Prop->AsObject()->GetStringField(TEXT("name")) == Name)
				{
					return Prop->AsObject();
				}
			}
		}
		return nullptr;
	}

	static bool Returned(const TSharedPtr<FJsonObject>& Result, const TCHAR* Name)
	{
		return FindProperty(Result, Name).IsValid();
	}

	static FString ComparedTo(const TSharedPtr<FJsonObject>& Result)
	{
		FString Out;
		Result->TryGetStringField(TEXT("compared_to"), Out);
		return Out;
	}

	static TArray<FString> Strings(const TSharedPtr<FJsonObject>& Result, const TCHAR* Field)
	{
		TArray<FString> Out;
		Result->TryGetStringArrayField(Field, Out);
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMonolithCDOOnlyModifiedBlueprintTest,
	"Monolith.Blueprint.CDOOnlyModified.Blueprint",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonolithCDOOnlyModifiedBlueprintTest::RunTest(const FString& /*Parameters*/)
{
	using namespace MonolithCDOOnlyModifiedTests;
	FFixture F;
	AActor* CDO = F.CDO();
	if (!TestNotNull(TEXT("Fixture CDO"), CDO))
	{
		return false;
	}
	CDO->InitialLifeSpan = 5.f;

	const TSharedPtr<FJsonObject> Result = Read(*this, F.Path);
	TestEqual(TEXT("Compared to the AActor CDO"), ComparedTo(Result), AActor::StaticClass()->GetDefaultObject()->GetPathName());
	TestTrue(TEXT("Changed inherited default is returned"), Returned(Result, TEXT("InitialLifeSpan")));
	TestTrue(TEXT("Blueprint variable is returned"), Returned(Result, OwnVariable));
	TestFalse(TEXT("Untouched inherited property is skipped"), Returned(Result, TEXT("bCanBeDamaged")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMonolithCDOOnlyModifiedUnchangedTest,
	"Monolith.Blueprint.CDOOnlyModified.Unchanged",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonolithCDOOnlyModifiedUnchangedTest::RunTest(const FString& /*Parameters*/)
{
	using namespace MonolithCDOOnlyModifiedTests;
	FFixture F;

	const TSharedPtr<FJsonObject> Result = Read(*this, F.Path);
	TestFalse(TEXT("Unchanged inherited default is skipped"), Returned(Result, TEXT("InitialLifeSpan")));
	TestTrue(TEXT("Blueprint variable is returned"), Returned(Result, OwnVariable));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMonolithCDOOnlyModifiedBlueprintParentTest,
	"Monolith.Blueprint.CDOOnlyModified.BlueprintParent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonolithCDOOnlyModifiedBlueprintParentTest::RunTest(const FString& /*Parameters*/)
{
	using namespace MonolithCDOOnlyModifiedTests;
	FFixture Parent;
	AActor* ParentCDO = Parent.CDO();
	if (!TestNotNull(TEXT("Parent CDO"), ParentCDO))
	{
		return false;
	}
	ParentCDO->InitialLifeSpan = 5.f;

	FFixture Child(Parent.BP->GeneratedClass, nullptr);
	AActor* ChildCDO = Child.CDO();
	if (!TestNotNull(TEXT("Child CDO"), ChildCDO))
	{
		return false;
	}
	// Same value as the Blueprint parent, different from AActor.
	ChildCDO->InitialLifeSpan = 5.f;
	ChildCDO->CustomTimeDilation = 2.f;

	const TSharedPtr<FJsonObject> Result = Read(*this, Child.Path);
	TestEqual(TEXT("Compared to the parent Blueprint's CDO"), ComparedTo(Result), ParentCDO->GetPathName());
	TestTrue(TEXT("Value the child changes is returned"), Returned(Result, TEXT("CustomTimeDilation")));
	TestFalse(TEXT("Value set by the parent Blueprint is skipped"), Returned(Result, TEXT("InitialLifeSpan")));
	TestFalse(TEXT("Variable inherited from the parent Blueprint is skipped"), Returned(Result, OwnVariable));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMonolithCDOOnlyModifiedFixedArrayTest,
	"Monolith.Blueprint.CDOOnlyModified.FixedArray",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonolithCDOOnlyModifiedFixedArrayTest::RunTest(const FString& /*Parameters*/)
{
	using namespace MonolithCDOOnlyModifiedTests;
	const FString Name = MakeAssetName(TEXT("Curve"));
	const FString Path = MakePackagePath(Name);
	UPackage* Package = CreatePackage(*Path);
	UCurveVector* Curve = NewObject<UCurveVector>(Package, FName(*Name), RF_Public | RF_Standalone);
	ON_SCOPE_EXIT
	{
		Curve->ClearFlags(RF_Standalone | RF_Public);
		Curve->MarkAsGarbage();
		Package->SetDirtyFlag(false);
		Package->MarkAsGarbage();
	};

	const TSharedPtr<FJsonObject> Before = Read(*this, Path);
	TestEqual(TEXT("Compared to the class CDO"), ComparedTo(Before), UCurveVector::StaticClass()->GetDefaultObject()->GetPathName());
	TestFalse(TEXT("Unchanged fixed-size array is skipped"), Returned(Before, TEXT("FloatCurves")));

	Curve->FloatCurves[1].AddKey(1.f, 7.f);

	const TSharedPtr<FJsonObject> Property = FindProperty(Read(*this, Path), TEXT("FloatCurves"));
	if (!TestTrue(TEXT("A change in element 1 only is returned"), Property.IsValid()))
	{
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Elements = nullptr;
	if (!TestTrue(TEXT("Every element is returned"), Property->TryGetArrayField(TEXT("elements"), Elements) && Elements->Num() == 3))
	{
		return false;
	}
	TestEqual(TEXT("Element 0 has no key"), (*Elements)[0]->AsObject()->GetArrayField(TEXT("Keys")).Num(), 0);
	TestEqual(TEXT("Element 1 has the new key"), (*Elements)[1]->AsObject()->GetArrayField(TEXT("Keys")).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FMonolithCDOOnlyModifiedPropertyNamesTest,
	"Monolith.Blueprint.CDOOnlyModified.PropertyNames",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMonolithCDOOnlyModifiedPropertyNamesTest::RunTest(const FString& /*Parameters*/)
{
	using namespace MonolithCDOOnlyModifiedTests;
	FFixture F;
	AActor* CDO = F.CDO();
	if (!TestNotNull(TEXT("Fixture CDO"), CDO))
	{
		return false;
	}
	CDO->InitialLifeSpan = 5.f;

	const TSharedPtr<FJsonObject> Result = Read(*this, F.Path, { TEXT("InitialLifeSpan"), TEXT("bCanBeDamaged"), TEXT("NotAProperty") });
	TestTrue(TEXT("Modified name is returned"), Returned(Result, TEXT("InitialLifeSpan")));
	TestEqual(TEXT("Unmodified name is listed as unmodified"), Strings(Result, TEXT("unmodified_property_names")), TArray<FString>{ TEXT("bCanBeDamaged") });
	TestEqual(TEXT("Only the unknown name is missing"), Strings(Result, TEXT("missing_property_names")), TArray<FString>{ TEXT("NotAProperty") });
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
