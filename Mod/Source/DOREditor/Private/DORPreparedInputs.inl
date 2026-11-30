bool DORPublicPreparedClosureVerified=false;

// The PowerShell entry verifies prepared originals and authoring inputs once.
// At the commandlet parsing boundary check only the contracts actually consumed,
// using UE4.27 Core's FSHA1 without adding a crypto dependency.
bool DORCheckPreparedMember(const FString& Root, const TSharedPtr<FJsonObject>& Member, FString* OutPath = nullptr)
{
    FString Relative, Expected;
    double Size = -1;
    if (!Member.IsValid() || !Member->TryGetStringField(TEXT("path"),Relative) ||
        !Member->TryGetStringField(TEXT("sha1"),Expected) || Expected.Len()!=40 ||
        !Member->TryGetNumberField(TEXT("bytes"),Size) || Relative.IsEmpty() ||
        !FPaths::IsRelative(Relative) || Relative.Contains(TEXT("..")) || Relative.Contains(TEXT("\\"))) return false;
    const FString Filename=FPaths::ConvertRelativePathToFull(Root/Relative);
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes,*Filename) || Bytes.Num()!=Size) return false;
    uint8 Digest[20];FSHA1::HashBuffer(Bytes.GetData(),Bytes.Num(),Digest);
    if (!BytesToHex(Digest,20).Equals(Expected,ESearchCase::IgnoreCase)) return false;
    if (OutPath) *OutPath=Filename;
    return true;
}

bool DORVerifyPreparedInputs(const FString& ReceiptFilename, const FString& PublicRoot,
    const TArray<FString>& RequiredFiles)
{
    FString Text;
    TSharedPtr<FJsonObject> Receipt;
    if (!FFileHelper::LoadFileToString(Text,*ReceiptFilename) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Receipt) || !Receipt.IsValid() ||
        Receipt->GetStringField(TEXT("schema"))!=TEXT("dor.public-prepared.v1") || !Receipt->GetBoolField(TEXT("complete"))) return false;
    const FString Root=FPaths::GetPath(FPaths::GetPath(FPaths::ConvertRelativePathToFull(ReceiptFilename)));
    TSet<FString> Verified;
    for (const auto& Value:Receipt->GetArrayField(TEXT("members")))
    {
        FString Filename;
        const auto Member=Value->AsObject();
        if(!Member.IsValid())return false;
        const FString Candidate=FPaths::ConvertRelativePathToFull(Root/Member->GetStringField(TEXT("path")));
        if(!RequiredFiles.ContainsByPredicate([&](const FString& Required){return Candidate==FPaths::ConvertRelativePathToFull(Required);}))continue;
        if (!DORCheckPreparedMember(Root,Member,&Filename) || Verified.Contains(Filename)) return false;
        Verified.Add(Filename);
    }
    for (const FString& Filename:RequiredFiles)
        if (!Verified.Contains(FPaths::ConvertRelativePathToFull(Filename))) return false;
    DORPublicPreparedClosureVerified=true;
    UE_LOG(LogDORGenerateAssets,Display,TEXT("Consumed prepared contracts verified; loaded native semantic guards remain required."));
    return true;
}
