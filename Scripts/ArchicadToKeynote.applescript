-- ArchicadToKeynote.applescript
-- Converts a folder of published Archicad PDFs into an editable Keynote presentation.
-- Zero external dependencies (no Python / Xcode Command Line Tools required).

on run argv
	if (count of argv) > 0 then
		set folderPath to item 1 of argv
		set targetFolder to POSIX file folderPath as alias
		processPdfFolder(targetFolder)
	else
		set chosenFolder to choose folder with prompt "Select the folder containing published Archicad PDFs:"
		processPdfFolder(chosenFolder)
	end if
end run

on open droppedItems
	repeat with anItem in droppedItems
		set itemInfo to info for anItem
		if folder of itemInfo then
			processPdfFolder(anItem)
		end if
	end repeat
end open

on basenameWithoutPdf(posixPath)
	set oldDelims to AppleScript's text item delimiters
	set AppleScript's text item delimiters to "/"
	set pathParts to text items of posixPath
	set fileName to item -1 of pathParts
	if (count of fileName) > 4 then
		set ext to text -4 thru -1 of fileName
		if ext is ".pdf" or ext is ".PDF" then
			set fileName to text 1 thru -5 of fileName
		end if
	end if
	set AppleScript's text item delimiters to "_"
	set nameParts to text items of fileName
	set AppleScript's text item delimiters to " "
	set cleanName to nameParts as text
	set AppleScript's text item delimiters to oldDelims
	return cleanName
end basenameWithoutPdf

on processPdfFolder(folderAlias)
	set folderPosix to POSIX path of folderAlias
	set pdfListText to do shell script "/usr/bin/find " & quoted form of folderPosix & " -type f \\( -iname '*.pdf' \\) ! -name '.*' | /usr/bin/sort -f"
	
	if pdfListText is "" then
		error "No PDF files were found in: " & folderPosix
	end if
	
	set AppleScript's text item delimiters to linefeed
	set pdfPaths to text items of pdfListText
	set AppleScript's text item delimiters to ""
	
	tell application "Keynote"
		activate
		try
			set newDoc to make new document with properties {document theme:theme "Basic White", width:1920, height:1080}
		on error
			try
				set newDoc to make new document with properties {document theme:theme "White", width:1920, height:1080}
			on error
				set newDoc to make new document with properties {width:1920, height:1080}
			end try
		end try
		
		tell newDoc
			try
				set blankMaster to master slide "Blank"
			on error
				set blankMaster to last master slide
			end try
			set isFirstSlide to true
			
			repeat with pdfPosix in pdfPaths
				set pdfPosixStr to pdfPosix as text
				if pdfPosixStr is not "" then
					set pdfAlias to POSIX file pdfPosixStr as alias
					set rawName to my basenameWithoutPdf(pdfPosixStr)
					
					if isFirstSlide then
						set targetSlide to current slide
						try
							set base slide of targetSlide to blankMaster
						end try
						try
							delete every iWork item of targetSlide
						end try
						set isFirstSlide to false
					else
						set targetSlide to make new slide at end of slides with properties {base slide:blankMaster}
					end if
					
					tell targetSlide
						set titleBox to make new text item with properties {object text:rawName, position:{64, 28}, width:1792, height:56}
						try
							set font of object text of titleBox to "Helvetica Neue"
							set size of object text of titleBox to 26
							set locked of titleBox to false
						end try
						
						set imgItem to make new image with properties {file:pdfAlias}
						try
							set locked of imgItem to false
							set imgW to width of imgItem
							set imgH to height of imgItem
							if imgW > 0 and imgH > 0 then
								set maxW to 1792
								set maxH to 920
								set scaleW to maxW / imgW
								set scaleH to maxH / imgH
								if scaleW < scaleH then
									set fitScale to scaleW
								else
									set fitScale to scaleH
								end if
								set newW to round (imgW * fitScale)
								set newH to round (imgH * fitScale)
								set width of imgItem to newW
								set height of imgItem to newH
								set position of imgItem to {(1920 - newW) / 2, 100 + ((maxH - newH) / 2)}
							end if
						end try
					end tell
				end if
			end repeat
			
			set current slide to slide 1
		end tell
	end tell
end processPdfFolder
